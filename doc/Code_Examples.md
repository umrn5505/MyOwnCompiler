# Citu Code Examples (Phase 1 Requirement 1)

> **Navigation:** [Master Spec](Citu_Compiler_Specification.md) · **Code Examples** · [Language Grammar](Language_Grammar.md) · [Language & Compiler Specification](Language_Specification.md) · [Phase 3 Parser & AST Design](Phase3_Parser_and_AST_Design.md) · [Phase 4 Semantic Analyzer Design](Phase4_Semantic_Analyzer_Design.md)

The three sample programs below follow every Citu rule: **one statement per line**, **one variable per declaration**, and **`{}` on every block**. The raw `.citu` files are also stored inside [`doc/examples/`](examples/):

- [`doc/examples/io.citu`](examples/io.citu) — Helper module prototypes
- [`doc/examples/01_grade_calculator.citu`](examples/01_grade_calculator.citu) — Student Grade Analyzer
- [`doc/examples/02_matrix_sensor_stats.citu`](examples/02_matrix_sensor_stats.citu) — 2D Matrix Sensor Filter
- [`doc/examples/03_inventory_struct.citu`](examples/03_inventory_struct.citu) — Struct Inventory System

---

## The `io.citu` Helper Module

Examples 1–3 include [`io.citu`](examples/io.citu), the small helper module that ships with the compiler. It only holds function **prototypes**. The function bodies are compiled once into the runtime library `libcitu.a`, and the linker (Phase 8) connects them to the program.

```c
// io.citu - helper routines provided by the Citu runtime library
void printLine(string text);
void printDivider();
```

`print(...)` and `input(...)` are **not** declared here. They are built-in keywords. The compiler turns them into calls to runtime functions such as `__citu_print_int` or `__citu_input_float`, depending on the argument type.

---

## Example 1: Student Grade Analyzer (`01_grade_calculator.citu`)

**Source file:** [`doc/examples/01_grade_calculator.citu`](examples/01_grade_calculator.citu)

```c
// 01_grade_calculator.citu
// Reads a student's marks and attendance, adds a bonus,
// and prints a letter grade with a short remark.

#include "io.citu"
#define PASS_MARK 50

/* Adds the bonus to the marks but never lets
   the total go above 100. */
int addBonus(int marks, int bonus) {
    int total = marks + bonus;
    if (total > 100) {
        total = 100;
    }
    return total;
}

int main() {
    const int BONUS = 5;
    int marks = 0;
    int attendance = 0;
    char grade = 'F';

    printLine("----- Student Grade Analyzer -----");
    print("Enter marks (0-100): ");
    input(marks);
    print("Enter attendance percentage: ");
    input(attendance);

    auto finalMarks = addBonus(marks, BONUS);
    bool passed = finalMarks >= PASS_MARK;
    print("Final marks after bonus: ", finalMarks);

    if (finalMarks >= 85 and attendance >= 75) {
        grade = 'A';
    } else if (finalMarks >= 70 and attendance >= 75) {
        grade = 'B';
    } else if (passed) {
        grade = 'C';
    } else {
        grade = 'F';
    }

    printDivider();
    switch (grade) {
        case 'A': {
            print("Grade A: Excellent work!");
        }
        case 'B': {
            print("Grade B: Good job, keep it up.");
        }
        case 'C': {
            print("Grade C: Passed.");
        }
        default: {
            print("Grade F: Failed. You needed at least ", PASS_MARK);
        }
    }

    return 0;
}
```

**Features shown:**
- `#include "io.citu"` and its prototypes `printLine` / `printDivider`, linked from `libcitu.a`.
- `#define PASS_MARK 50`: the preprocessor replaces `PASS_MARK` with `50` before lexing.
- A user function `int addBonus(int marks, int bonus)` with a nested `if` block.
- `const int BONUS = 5;` (must be initialized on the same line, can't be changed later).
- `auto finalMarks = addBonus(...)`: the type `int` is inferred from the function's return type.
- An `if` / `else if` / `else` chain using the word operator `and`.
- `switch` / `case` / `default` where every case has its own `{}` scope.

> [!NOTE]
> Citu's `switch` **does not fall through**. Because each `case` already has its own `{}` block, control leaves the `switch` when that block ends. A `break` inside a case is still allowed if you want to leave the case early, but it isn't required.

---

## Example 2: 2D Matrix Sensor Filter (`02_matrix_sensor_stats.citu`)

**Source file:** [`doc/examples/02_matrix_sensor_stats.citu`](examples/02_matrix_sensor_stats.citu)

```c
// 02_matrix_sensor_stats.citu
// Reads a 2x3 grid of sensor readings, skips faulty (negative)
// values, stops at the end marker 999, and prints statistics.

#include "io.citu"
#define ROWS 2
#define COLS 3
#define STOP_CODE 999

// Accepts a reading if it is not negative. The static counter
// remembers how many valid readings were seen across all calls.
bool acceptReading(int reading) {
    static int validCount = 0;
    if (reading < 0) {
        return false;
    }
    validCount++;
    print("Valid reading #", validCount, ": ", reading);
    return true;
}

int main() {
    int grid[ROWS][COLS];
    int sum = 0;
    int count = 0;
    bool stopped = false;

    print("Enter ", ROWS * COLS, " readings (999 marks the end):");
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            input(grid[r][c]);
        }
    }

    printDivider();
    for (int r = 0; r < ROWS; r++) {
        for (int c = 0; c < COLS; c++) {
            int value = grid[r][c];
            if (value == STOP_CODE) {
                stopped = true;
                break;
            }
            if (not acceptReading(value)) {
                print("Skipping faulty reading at [", r, "][", c, "]");
                continue;
            }
            sum += value;
            count++;
        }
        if (stopped) {
            break;
        }
    }

    if (count > 0) {
        float average = sum * 1.0 / count;
        print("Valid readings: ", count);
        print("Average: ", average);
    } else {
        print("No valid readings found.");
    }

    int row = 0;
    while (row < ROWS) {
        int rowTotal = 0;
        for (int c = 0; c < COLS; c++) {
            rowTotal += grid[row][c];
        }
        print("Row ", row, " raw total = ", rowTotal);
        row++;
    }

    return 0;
}
```

**Features shown:**
- A **multidimensional array** `int grid[ROWS][COLS];`, which becomes `int grid[2][3];` after macro expansion.
- Nested `for` loops that read and write `grid[r][c]`.
- A function with a **`static`** local, `static int validCount = 0;`. It is initialized only once and keeps its value between calls (it is stored in `.data`, not on the stack).
- `continue` skips negative readings, and `break` stops the inner loop at `999`. A `bool` flag is then used to break the outer loop too.
- A `while` loop that walks the rows, with a `for` loop nested inside it.
- Mixed `int`/`float` arithmetic (`sum * 1.0 / count`), where the `int` is widened to `float`.
- The word operator `not` applied to a function call result.

---

## Example 3: Struct Inventory System (`03_inventory_struct.citu`)

**Source file:** [`doc/examples/03_inventory_struct.citu`](examples/03_inventory_struct.citu)

```c
// 03_inventory_struct.citu
// Keeps two products in structs, asks the user how many laptops
// to buy, and prints the bill including tax.

#include "io.citu"
#define TAX_RATE 0.17

struct Item {
    int id;
    float price;
    int quantity;
    bool inStock;
};

float calculateTotal(float unitPrice, int qty) {
    float subtotal = unitPrice * qty;
    float tax = subtotal * TAX_RATE;
    return subtotal + tax;
}

int main() {
    Item laptop;
    laptop.id = 101;
    laptop.price = 85000.0;
    laptop.quantity = 4;
    laptop.inStock = true;

    Item mouse;
    mouse.id = 102;
    mouse.price = 1500.5;
    mouse.quantity = 0;
    mouse.inStock = false;

    int userQty = 0;
    printLine("----- Inventory -----");
    print("Laptop #", laptop.id, " costs ", laptop.price);
    print("Mouse #", mouse.id, " costs ", mouse.price);
    printDivider();

    print("How many laptops do you want? ");
    input(userQty);

    if (not laptop.inStock) {
        print("Sorry, laptops are out of stock.");
    } else if (userQty <= 0) {
        print("Quantity must be at least 1.");
    } else if (userQty > laptop.quantity) {
        print("Only ", laptop.quantity, " laptops are available.");
    } else {
        float total = calculateTotal(laptop.price, userQty);
        laptop.quantity -= userQty;
        if (laptop.quantity == 0) {
            laptop.inStock = false;
        }
        print("Total bill (incl. tax): ", total);
        print("Laptops left in stock: ", laptop.quantity);
    }

    if (mouse.inStock or mouse.quantity > 0) {
        print("Mice are available too.");
    } else {
        print("Mice: restocking soon.");
    }

    return 0;
}
```

**Features shown:**
- `struct Item` with `int`, `float`, and `bool` members. Each member goes on its own line because of the one-statement-per-line rule, so the compact form `struct Item { int id; float price; int quantity; bool inStock; };` has to be written over several lines in real Citu code.
- Struct variables (`Item laptop;`) and dot-operator access on both sides of `=` (`laptop.id = 101;`, `laptop.quantity -= userQty;`).
- A function `float calculateTotal(float unitPrice, int qty)` that takes a struct member as an argument (`laptop.price`).
- `input(userQty);` for reading, and `print(...)` with several comma-separated arguments.
- The word operators `not` and `or` used in conditions.
