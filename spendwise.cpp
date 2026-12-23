// SpendWise - Expense Management System
//
// Features:
//   - Add, view, search, update and delete expenses
//   - Data saved to files, so nothing is lost between runs
//   - Category and monthly spending reports
//   - Monthly budget limits per category, with warnings
//   - Input validation (real dates, positive amounts, no empty fields)
//   - Export to CSV (opens in Excel)
//
// Build:  g++ -std=c++17 -Wall -Wextra -o spendwise spendwise.cpp
// Run:    ./spendwise      (spendwise.exe on Windows)

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace std;

// ============================================================================
// Helpers
// ============================================================================
static string trim(const string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static string toLower(string s) {
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}

// Remove the file delimiter so user text can never corrupt the data file.
static string clean(string s) {
    s.erase(remove(s.begin(), s.end(), '|'), s.end());
    return trim(s);
}

static string normalizeCategory(const string& s) {
    string c = toLower(clean(s));
    if (!c.empty()) c[0] = static_cast<char>(toupper(static_cast<unsigned char>(c[0])));
    return c;
}

static bool isLeap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

// Accepts only real calendar dates in YYYY-MM-DD format.
static bool validDate(const string& d) {
    if (d.size() != 10 || d[4] != '-' || d[7] != '-') return false;
    for (size_t i = 0; i < d.size(); ++i)
        if (i != 4 && i != 7 && !isdigit(static_cast<unsigned char>(d[i]))) return false;

    int y = stoi(d.substr(0, 4));
    int m = stoi(d.substr(5, 2));
    int day = stoi(d.substr(8, 2));
    if (y < 1900 || y > 2100 || m < 1 || m > 12 || day < 1) return false;

    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int maxDay = days[m - 1] + ((m == 2 && isLeap(y)) ? 1 : 0);
    return day <= maxDay;
}

static string today() {
    time_t now = time(nullptr);
    char buf[11];
    strftime(buf, sizeof(buf), "%Y-%m-%d", localtime(&now));
    return buf;
}

static string money(double v) {
    ostringstream out;
    out << fixed << setprecision(2) << v;
    return out.str();
}

static string csvQuote(const string& s) {
    string out = "\"";
    for (char c : s) out += (c == '"') ? "\"\"" : string(1, c);
    return out + "\"";
}

static bool parseDouble(const string& s, double& out) {
    try {
        size_t pos = 0;
        out = stod(s, &pos);
        return pos == s.size() && isfinite(out);
    } catch (...) {
        return false;
    }
}

// ============================================================================
// Input (every read is a full line, so bad input can never break cin)
// ============================================================================
static string ask(const string& prompt) {
    cout << prompt;
    string line;
    if (!getline(cin, line)) {  // input closed (Ctrl+D / end of file)
        cout << "\nGoodbye!\n";
        exit(0);
    }
    return trim(line);
}

static int askInt(const string& prompt) {
    while (true) {
        string s = ask(prompt);
        try {
            size_t pos = 0;
            int v = stoi(s, &pos);
            if (pos == s.size()) return v;
        } catch (...) {
        }
        cout << "  Please enter a whole number.\n";
    }
}

// current < 0 means "no existing value" (so Enter is not accepted as "keep").
static double askAmount(const string& prompt, double current = -1) {
    while (true) {
        string s = ask(prompt);
        if (s.empty() && current >= 0) return current;
        double v = 0;
        if (parseDouble(s, v) && v > 0 && v < 1e9) return v;
        cout << "  Please enter a positive amount.\n";
    }
}

static string askDate(const string& prompt, const string& current = "") {
    while (true) {
        string s = ask(prompt);
        if (s.empty()) return current.empty() ? today() : current;
        if (validDate(s)) return s;
        cout << "  Use YYYY-MM-DD and a real date (e.g. 2025-03-18).\n";
    }
}

static string askText(const string& prompt, bool required, const string& current = "") {
    while (true) {
        string s = clean(ask(prompt));
        if (s.empty() && !current.empty()) return current;
        if (!s.empty() || !required) return s;
        cout << "  This field can't be empty.\n";
    }
}

// ============================================================================
// Expense
// ============================================================================
struct Expense {
    int id = 0;
    string date;  // YYYY-MM-DD
    string category;
    string description;
    double amount = 0.0;

    string serialize() const {
        ostringstream out;
        out << id << '|' << date << '|' << category << '|' << description << '|' << money(amount);
        return out.str();
    }

    static bool deserialize(const string& line, Expense& e) {
        vector<string> parts;
        stringstream ss(line);
        string token;
        while (getline(ss, token, '|')) parts.push_back(token);
        if (parts.size() != 5) return false;
        try {
            e.id = stoi(parts[0]);
            e.date = parts[1];
            e.category = parts[2];
            e.description = parts[3];
            e.amount = stod(parts[4]);
        } catch (...) {
            return false;
        }
        return validDate(e.date) && !e.category.empty();
    }
};

// ============================================================================
// ExpenseManager
// ============================================================================
class ExpenseManager {
public:
    ExpenseManager(string dataFile, string budgetFile)
        : dataFile_(move(dataFile)), budgetFile_(move(budgetFile)) {}

    // ---- Persistence -------------------------------------------------------
    void load() {
        ifstream in(dataFile_);
        string line;
        int skipped = 0;
        while (getline(in, line)) {
            if (trim(line).empty()) continue;
            Expense e;
            if (Expense::deserialize(line, e)) {
                expenses_.push_back(e);
                nextId_ = max(nextId_, e.id + 1);
            } else {
                ++skipped;
            }
        }
        ifstream bin(budgetFile_);
        while (getline(bin, line)) {
            size_t sep = line.find('|');
            double limit = 0;
            if (sep != string::npos && parseDouble(line.substr(sep + 1), limit))
                budgets_[line.substr(0, sep)] = limit;
        }
        cout << "Loaded " << expenses_.size() << " expense(s).";
        if (skipped) cout << " (" << skipped << " damaged line(s) skipped)";
        cout << "\n";
    }

    void save() const {
        ofstream out(dataFile_);
        if (!out) {
            cout << "  Warning: could not write to " << dataFile_ << "\n";
            return;
        }
        for (const auto& e : expenses_) out << e.serialize() << "\n";

        ofstream bout(budgetFile_);
        for (const auto& entry : budgets_) bout << entry.first << '|' << money(entry.second) << "\n";
    }

    // ---- Core operations ---------------------------------------------------
    void add() {
        cout << "\n-- Add expense --\n";
        Expense e;
        e.id = nextId_++;
        e.date = askDate("Date (YYYY-MM-DD, Enter for today): ");
        e.category = normalizeCategory(askText("Category (e.g. Food, Travel): ", true));
        e.description = askText("Description (optional): ", false);
        e.amount = askAmount("Amount: ");
        expenses_.push_back(e);
        save();
        cout << "  Added expense #" << e.id << ".\n";
        checkBudget(e);
    }

    void list() const {
        vector<const Expense*> rows;
        for (const auto& e : expenses_) rows.push_back(&e);
        sort(rows.begin(), rows.end(), [](const Expense* a, const Expense* b) {
            return a->date != b->date ? a->date < b->date : a->id < b->id;
        });
        printTable(rows);
    }

    void search() const {
        string keyword = toLower(askText("Search keyword (category, description or date): ", true));
        vector<const Expense*> rows;
        for (const auto& e : expenses_) {
            if (toLower(e.category).find(keyword) != string::npos ||
                toLower(e.description).find(keyword) != string::npos ||
                e.date.find(keyword) != string::npos)
                rows.push_back(&e);
        }
        printTable(rows);
    }

    void update() {
        int id = askInt("ID of the expense to update: ");
        Expense* e = find(id);
        if (!e) {
            cout << "  No expense with ID " << id << ".\n";
            return;
        }
        cout << "  Press Enter to keep the current value.\n";
        e->date = askDate("Date [" + e->date + "]: ", e->date);
        e->category = normalizeCategory(askText("Category [" + e->category + "]: ", true, e->category));
        e->description = askText("Description [" + e->description + "]: ", false, e->description);
        e->amount = askAmount("Amount [" + money(e->amount) + "]: ", e->amount);
        save();
        cout << "  Updated expense #" << id << ".\n";
        checkBudget(*e);
    }

    void remove() {
        int id = askInt("ID of the expense to delete: ");
        auto it = find_if(expenses_.begin(), expenses_.end(), [id](const Expense& e) { return e.id == id; });
        if (it == expenses_.end()) {
            cout << "  No expense with ID " << id << ".\n";
            return;
        }
        string answer = toLower(ask("Delete \"" + it->category + " - " + money(it->amount) + "\"? (y/n): "));
        if (answer != "y" && answer != "yes") {
            cout << "  Cancelled.\n";
            return;
        }
        expenses_.erase(it);
        save();
        cout << "  Deleted.\n";
    }

    // ---- Reports -----------------------------------------------------------
    void categoryReport() const {
        string month = ask("Month (YYYY-MM) or Enter for all time: ");
        if (!month.empty() && !validDate(month + "-01")) {
            cout << "  Invalid month.\n";
            return;
        }

        map<string, pair<double, int>> totals;  // category -> (sum, count)
        double grand = 0;
        for (const auto& e : expenses_) {
            if (!month.empty() && e.date.compare(0, 7, month) != 0) continue;
            totals[e.category].first += e.amount;
            totals[e.category].second += 1;
            grand += e.amount;
        }
        if (totals.empty()) {
            cout << "  No expenses for that period.\n";
            return;
        }

        vector<pair<string, pair<double, int>>> rows(totals.begin(), totals.end());
        sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.second.first > b.second.first; });

        cout << "\nSpending by category (" << (month.empty() ? "all time" : month) << ")\n";
        cout << left << setw(16) << "Category" << right << setw(7) << "Count" << setw(12) << "Total"
             << setw(8) << "Share" << "\n"
             << string(43, '-') << "\n";
        for (const auto& row : rows) {
            const string& category = row.first;
            const pair<double, int>& data = row.second;
            double share = data.first / grand * 100.0;
            cout << left << setw(16) << category.substr(0, 15) << right << setw(7) << data.second << setw(12)
                 << money(data.first) << setw(7) << fixed << setprecision(1) << share << "%  "
                 << string(static_cast<size_t>(share / 5), '#') << "\n";
        }
        cout << string(43, '-') << "\n"
             << left << setw(16) << "Total" << right << setw(19) << money(grand) << "\n";
    }

    void monthlyReport() const {
        map<string, pair<double, int>> months;  // YYYY-MM -> (sum, count)
        for (const auto& e : expenses_) {
            months[e.date.substr(0, 7)].first += e.amount;
            months[e.date.substr(0, 7)].second += 1;
        }
        if (months.empty()) {
            cout << "  No expenses yet.\n";
            return;
        }

        cout << "\nMonthly spending\n"
             << left << setw(10) << "Month" << right << setw(7) << "Count" << setw(12) << "Total"
             << setw(14) << "vs previous" << "\n"
             << string(43, '-') << "\n";
        double previous = -1;
        for (const auto& entry : months) {
            const string& month = entry.first;
            const pair<double, int>& data = entry.second;
            string change = "-";
            if (previous > 0) {
                double pct = (data.first - previous) / previous * 100.0;
                ostringstream out;
                out << showpos << fixed << setprecision(1) << pct << "%";
                change = out.str();
            }
            cout << left << setw(10) << month << right << setw(7) << data.second << setw(12) << money(data.first)
                 << setw(14) << change << "\n";
            previous = data.first;
        }
    }

    // ---- Budgets -----------------------------------------------------------
    void setBudget() {
        string category = normalizeCategory(askText("Category to set a monthly budget for: ", true));
        double limit = askAmount("Monthly limit for " + category + ": ");
        budgets_[category] = limit;
        save();
        cout << "  Budget set: " << category << " = " << money(limit) << " per month.\n";
    }

    void showBudgets() const {
        if (budgets_.empty()) {
            cout << "  No budgets set yet. Use option 8.\n";
            return;
        }
        string month = today().substr(0, 7);
        cout << "\nBudgets for " << month << "\n"
             << left << setw(16) << "Category" << right << setw(11) << "Spent" << setw(11) << "Limit"
             << setw(8) << "Used" << "  Status\n"
             << string(55, '-') << "\n";
        for (const auto& entry : budgets_) {
            const string& category = entry.first;
            double limit = entry.second;
            double spent = monthTotal(category, month);
            double used = spent / limit * 100.0;
            string status = used > 100 ? "OVER BUDGET" : (used >= 80 ? "Near limit" : "OK");
            cout << left << setw(16) << category.substr(0, 15) << right << setw(11) << money(spent) << setw(11)
                 << money(limit) << setw(7) << fixed << setprecision(0) << used << "%  " << status << "\n";
        }
    }

    // ---- Export ------------------------------------------------------------
    void exportCsv() const {
        const string file = "expenses_export.csv";
        ofstream out(file);
        if (!out) {
            cout << "  Could not create " << file << "\n";
            return;
        }
        out << "ID,Date,Category,Description,Amount\n";
        for (const auto& e : expenses_)
            out << e.id << ',' << e.date << ',' << csvQuote(e.category) << ',' << csvQuote(e.description) << ','
                << money(e.amount) << "\n";
        cout << "  Exported " << expenses_.size() << " expense(s) to " << file << "\n";
    }

private:
    vector<Expense> expenses_;
    map<string, double> budgets_;  // category -> monthly limit
    int nextId_ = 1;
    string dataFile_;
    string budgetFile_;

    Expense* find(int id) {
        for (auto& e : expenses_)
            if (e.id == id) return &e;
        return nullptr;
    }

    double monthTotal(const string& category, const string& month) const {
        double total = 0;
        for (const auto& e : expenses_)
            if (e.category == category && e.date.compare(0, 7, month) == 0) total += e.amount;
        return total;
    }

    // Warn when an expense pushes its category past (or near) the monthly budget.
    void checkBudget(const Expense& e) const {
        auto it = budgets_.find(e.category);
        if (it == budgets_.end()) return;
        double spent = monthTotal(e.category, e.date.substr(0, 7));
        double limit = it->second;
        if (spent > limit)
            cout << "  ** OVER BUDGET: " << e.category << " is at " << money(spent) << " of " << money(limit)
                 << " for " << e.date.substr(0, 7) << " **\n";
        else if (spent >= 0.8 * limit)
            cout << "  Heads up: " << e.category << " has used " << fixed << setprecision(0)
                 << spent / limit * 100.0 << "% of its " << e.date.substr(0, 7) << " budget.\n";
    }

    static void printTable(const vector<const Expense*>& rows) {
        if (rows.empty()) {
            cout << "  No expenses found.\n";
            return;
        }
        cout << "\n"
             << left << setw(5) << "ID" << setw(12) << "Date" << setw(15) << "Category" << setw(30) << "Description"
             << right << setw(12) << "Amount" << "\n"
             << string(74, '-') << "\n";
        double total = 0;
        for (const Expense* e : rows) {
            string desc = e->description.size() > 28 ? e->description.substr(0, 25) + "..." : e->description;
            cout << left << setw(5) << e->id << setw(12) << e->date << setw(15) << e->category.substr(0, 14)
                 << setw(30) << desc << right << setw(12) << money(e->amount) << "\n";
            total += e->amount;
        }
        cout << string(74, '-') << "\n"
             << left << setw(62) << ("Total (" + to_string(rows.size()) + " items)") << right << setw(12)
             << money(total) << "\n";
    }
};

// ============================================================================
// Main menu
// ============================================================================
int main() {
    ExpenseManager manager("expenses.txt", "budgets.txt");
    cout << "=====================================\n"
         << "      SpendWise - Expense Manager\n"
         << "=====================================\n";
    manager.load();

    while (true) {
        cout << "\n 1. Add expense\n"
             << " 2. View all expenses\n"
             << " 3. Search\n"
             << " 4. Update expense\n"
             << " 5. Delete expense\n"
             << " 6. Category report\n"
             << " 7. Monthly report\n"
             << " 8. Set monthly budget\n"
             << " 9. View budgets\n"
             << "10. Export to CSV\n"
             << " 0. Exit\n";

        switch (askInt("Choose an option: ")) {
            case 1: manager.add(); break;
            case 2: manager.list(); break;
            case 3: manager.search(); break;
            case 4: manager.update(); break;
            case 5: manager.remove(); break;
            case 6: manager.categoryReport(); break;
            case 7: manager.monthlyReport(); break;
            case 8: manager.setBudget(); break;
            case 9: manager.showBudgets(); break;
            case 10: manager.exportCsv(); break;
            case 0:
                cout << "Goodbye!\n";
                return 0;
            default: cout << "  Invalid option. Choose 0-10.\n";
        }
    }
}
