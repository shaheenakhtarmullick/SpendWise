SpendWise: Expense Manager in C++
A fast command-line app that shows where your money goes and warns you before you overspend.

Why I built it?
I was exploring the idea of starting a small flower-making business and wanted to know what it would really cost to run: supplies, packaging, and other expenses. Tracking it on paper wasn't working, so I built SpendWise to log costs by category, see where most of the money would go, and set monthly limits.
 It helped me plan a realistic budget before spending anything.

What it does?
Manage expenses: add, view, search, update, and delete
1.	Categories: organize spending (supplies, packaging, and more)
2.	Reports:  category breakdowns and monthly totals with month-over-month change
3.	Budget alerts: set monthly limits per category, with warnings at 80% and when you go over
4.	Auto-save: your data is still there next time you open it
5.	CSV export: open your records in Excel

Why it's practical
No installs, no accounts, no internet. It runs in a terminal and keeps your data in plain files that you own. Budget alerts appear the moment you log an expense, so you catch overspending early instead of at the end of the month.

Built with: 
C++17 · Object-Oriented Design (`Expense`, `ExpenseManager`) · STL (`vector`, `map`) · File Handling

## Run it
```
g++ -std=c++17 -o spendwise spendwise.cpp
./spendwise
```

What I learned:
Designing classes, handling messy user input safely, and building something I could genuinely use for planning.
