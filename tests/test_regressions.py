"""Run with: python3 tests/test_regressions.py [path/to/code]"""

import subprocess
import sys
import tempfile
import unittest
from decimal import Decimal, ROUND_HALF_UP
from pathlib import Path
from random import Random


ROOT = "su root sjtu\n"
EMPTY_BOOK = "a\t\t\t\t0.00\t0\n"
EXECUTABLE = Path("./code").resolve()


class BookstoreRegressions(unittest.TestCase):
    def setUp(self):
        data = tempfile.TemporaryDirectory()
        self.addCleanup(data.cleanup)
        self.data_dir = data.name

    def check_output(self, commands, expected):
        result = subprocess.run(
            [str(EXECUTABLE)], cwd=self.data_dir, input=commands.encode(),
            capture_output=True, timeout=10,
        )
        self.assertEqual(result.returncode, 0, result.stderr.decode(errors="replace"))
        self.assertEqual(result.stdout, expected.encode())

    def test_account_permissions_and_nested_login(self):
        self.check_output(
            "show\nregister alice pw Alice\n" + ROOT
            + "useradd clerk pw 3 Clerk\nsu clerk\nuseradd eve pw 3 Eve\n"
            "su alice\nselect a\nlogout\nlogout\ndelete clerk\nsu clerk pw\nexit\nshow\n",
            "Invalid\n" * 4,
        )

    def test_supplied_passwords_are_always_checked(self):
        self.check_output(
            "su root\nsu root wrong\n" + ROOT + "useradd clerk abcd 3 Clerk\nsu clerk wrong\n"
            "passwd clerk wrong newpw\nsu clerk abcd\npasswd clerk newpw\nlogout\n"
            "passwd clerk newpw\nsu clerk abcd\nsu clerk\nlogout\nlogout\nsu clerk newpw\n",
            "Invalid\n" * 6,
        )
        self.check_output("su clerk abcd\nsu clerk newpw\nshow\n", "Invalid\n\n")

    def test_book_filters_and_transactions(self):
        self.check_output(
            ROOT + 'select b\nmodify -name="Common" -author="Author" -keyword="k|j" -price=2.50\n'
            'import 3 4.30\nselect a\nmodify -name="Common" -author="Author" -keyword="k" -price=1\n'
            'import 2 1.25\nshow -name="Common"\nshow -author="Author"\nshow -keyword="k"\n'
            'buy b 2\nshow -ISBN=b\nshow -ISBN=missing\nshow finance 2\nshow finance\n',
            "a\tCommon\tAuthor\tk\t1.00\t2\nb\tCommon\tAuthor\tk|j\t2.50\t3\n" * 3
            + "5.00\nb\tCommon\tAuthor\tk|j\t2.50\t1\n\n+ 5.00 - 1.25\n+ 5.00 - 5.55\n",
        )

    def test_selected_book_and_indexes_follow_rename(self):
        self.check_output(
            ROOT + 'select old\nmodify -name="Name" -keyword="key" -price=4.20\n'
            'su root sjtu\nselect old\nmodify -ISBN=new\nlogout\nimport 2 1.25\nquit\n',
            "",
        )
        renamed = "new\tName\t\tkey\t4.20\t1\n"
        self.check_output(
            ROOT + 'show -ISBN=old\nbuy new 1\nshow -name="Name"\nshow -keyword="key"\n'
            'show finance 2\nshow finance\n',
            "\n4.20\n" + renamed * 2 + "+ 4.20 - 1.25\n" * 2,
        )

    def test_zero_finance_count_prints_empty_line(self):
        self.check_output(
            ROOT + "show finance 0\nshow finance\nselect a\nimport 1 1\nshow finance 0\n",
            "\n+ 0.00 - 0.00\n\n",
        )
        self.check_output(ROOT + "show finance 0\n", "\n")

    def test_zero_import_cost_does_not_change_stock_or_finance(self):
        self.check_output(
            ROOT + "select a\nimport 1 0\nimport 1 0.00\nimport 1 .\nshow -ISBN=a\nshow finance 1\n",
            "Invalid\n" * 3 + EMPTY_BOOK + "Invalid\n",
        )

    def test_empty_options_are_invalid_but_zero_price_is_valid(self):
        self.check_output(
            ROOT + 'select a\nmodify\nmodify -price=\nmodify -price=.\nmodify -ISBN=\n'
            'show -ISBN=\nmodify -name=""\nmodify -price=0\nshow -ISBN=a\n',
            "Invalid\n" * 6 + EMPTY_BOOK,
        )

    def test_empty_and_duplicate_keyword_segments(self):
        self.check_output(
            ROOT + 'select a\nmodify -keyword="k|"\nmodify -keyword="|k"\n'
            'modify -keyword="k||j"\nmodify -keyword="k|k"\nshow -ISBN=a\n',
            "Invalid\n" * 4 + EMPTY_BOOK,
        )

    def test_closing_quote_must_end_the_option(self):
        self.check_output(
            ROOT + 'select a\nmodify -name="Name"garbage\nshow -name="Name"garbage\n'
            'modify -author="Author"garbage\nshow -keyword="k"garbage\nshow -ISBN=a\n',
            "Invalid\n" * 4 + EMPTY_BOOK,
        )

    def test_rejected_book_changes_leave_book_and_indexes_untouched(self):
        self.check_output(
            ROOT + 'select a\nselect b\nmodify -name="Original"\n'
            'modify -name="Changed" -ISBN=a\nmodify -name="Changed" -ISBN=b\n'
            'modify -name="Changed" -price=bad\nmodify -name="Changed" -keyword="k|k"\n'
            'modify -name="Changed" -name="Other"\nshow -name="Changed"\nshow -name="Original"\n',
            "Invalid\n" * 5 + "\nb\tOriginal\t\t\t0.00\t0\n",
        )

    def test_isbn_conflict_is_detected_after_storage_splits(self):
        books = "".join(f"select b{i:03d}\n" for i in range(501))
        self.check_output(
            ROOT + books + 'select b000\nmodify -name="Changed" -ISBN=b500\n'
            'show -ISBN=b000\nshow -ISBN=b500\n',
            "Invalid\nb000\t\t\t\t0.00\t0\nb500\t\t\t\t0.00\t0\n",
        )

    def test_deleting_an_entire_early_block_does_not_break_later_lookups(self):
        registrations = "".join(f"register a{i:03d} pw Person\n" for i in range(500))
        removals = "".join(f"delete a{i:03d}\n" for i in range(250))
        self.check_output(ROOT + registrations + removals + "register zzz pw Person\n", "")
        self.check_output('su a250 pw\nshow\nlogout\nsu a001 pw\nsu zzz pw\nshow\n', "\nInvalid\n\n")

    def test_quantity_range_applies_to_import_buy_and_finance(self):
        self.check_output(
            ROOT + "select a\nimport 4294967297 1\nimport 2147483648 1\nshow -ISBN=a\n"
            "import 2147483647 1\nbuy a 4294967297\nshow finance 4294967297\n"
            "buy a 2147483647\nshow -ISBN=a\n",
            "Invalid\n" * 2 + EMPTY_BOOK + "Invalid\n" * 2 + "0.00\n" + EMPTY_BOOK,
        )

    def test_large_prices_and_financial_totals_across_restarts(self):
        self.check_output(
            ROOT + "select a\nmodify -price=30000000\nimport 1 30000000\n"
            "show -ISBN=a\nbuy a 1\nshow finance\nquit\n",
            "a\t\t\t\t30000000.00\t1\n30000000.00\n+ 30000000.00 - 30000000.00\n",
        )
        self.check_output(
            ROOT + "show finance\nshow finance 2\nshow finance 1\nquit\n",
            "+ 30000000.00 - 30000000.00\n" * 2 + "+ 30000000.00 - 0.00\n",
        )
        self.check_output(ROOT + "show finance\n", "+ 30000000.00 - 30000000.00\n")

    def test_only_spaces_separate_tokens_with_lf_or_crlf_endings(self):
        self.check_output(
            "su\troot sjtu\n\t\nshow\n\nsu root sjtu\r\n   \r\n   show   finance  0  \r\n",
            "Invalid\n" * 3 + "\n",
        )

    def test_bare_carriage_returns_separate_commands(self):
        self.check_output("su root sjtu\rshow finance\rshow finance 0\r", "+ 0.00 - 0.00\n\n")

    def test_bulk_purchase_and_stock_sum_above_integer_limit(self):
        price = 9999999999999
        count = 2147483647
        self.check_output(
            ROOT + f"select a\nmodify -price={price}\nimport {count} 1\nimport 1 1\nshow\nquit\n",
            f"a\t\t\t\t{price}.00\t{count + 1}\n",
        )
        self.check_output(
            ROOT + f"buy a {count}\nshow\nshow finance 2\n",
            f"{price * count}.00\na\t\t\t\t{price}.00\t1\n+ {price * count}.00 - 1.00\n",
        )
        self.check_output(ROOT + "show finance\n", f"+ {price * count}.00 - 2.00\n")

    def test_reports_require_root_and_logs_do_not_expose_passwords(self):
        self.check_output("log\nreport finance\n" + ROOT + "log extra\nreport employee extra\n"
                          "useradd clerk secret 3 Clerk\nsu clerk\nselect a\n"
                          "import 2 1.50\nreport employee\nquit\n", "Invalid\n" * 5)
        self.check_output(ROOT + "report finance\n",
                          "Type\tOperator\tISBN\tQuantity\tAmount\nimport\tclerk\ta\t2\t1.50\n+ 0.00 - 1.50\n")
        result = subprocess.run([str(EXECUTABLE)], cwd=self.data_dir,
                                input=(ROOT + "report employee\nlog\n").encode(),
                                capture_output=True, timeout=10, check=True)
        employee, complete = result.stdout.split(b"Time\tOperator\tOperation\tDetails\n")[1:]
        self.assertIn(b"\tclerk\tselect\ta\n", employee)
        self.assertNotIn(b"\troot\t", employee)
        self.assertIn(b"\troot\tuseradd\tclerk\n", complete)
        self.assertNotIn(b"secret", result.stdout)
        self.assertNotIn(b"sjtu", result.stdout)

    def test_random_finance_and_inventory_across_restarts(self):
        rng = Random(3521)
        ledger = []
        stock = 0
        price = Decimal(0)

        def display(value):
            return str(value.quantize(Decimal("0.01"), rounding=ROUND_HALF_UP))

        for _ in range(10):
            commands = [ROOT, "select a\n"]
            output = []
            for _ in range(100):
                operation = rng.randrange(5)
                count = rng.randrange(1, 20)
                amount = Decimal(rng.randrange(1, 100000)).scaleb(-4)
                if operation == 0:
                    commands.append(f"modify -price={amount:f}\n")
                    price = amount
                elif operation == 1:
                    commands.append(f"import {count} {amount:f}\n")
                    stock += count
                    ledger.append((Decimal(0), amount))
                elif operation == 2:
                    commands.append(f"buy a {count}\n")
                    if count > stock:
                        output.append("Invalid\n")
                    else:
                        stock -= count
                        ledger.append((price * count, Decimal(0)))
                        output.append(display(price * count) + "\n")
                elif operation == 3:
                    commands.append("show -ISBN=a\n")
                    output.append(f"a\t\t\t\t{display(price)}\t{stock}\n")
                else:
                    selection = rng.choice([-1, 0, count])
                    commands.append("show finance\n" if selection < 0 else f"show finance {selection}\n")
                    if selection == 0:
                        output.append("\n")
                    elif selection > len(ledger):
                        output.append("Invalid\n")
                    else:
                        records = ledger if selection < 0 else ledger[-selection:]
                        income = sum((row[0] for row in records), Decimal(0))
                        cost = sum((row[1] for row in records), Decimal(0))
                        output.append(f"+ {display(income)} - {display(cost)}\n")
            self.check_output("".join(commands), "".join(output))


if __name__ == "__main__":
    if len(sys.argv) > 1 and not sys.argv[1].startswith("-"):
        EXECUTABLE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
