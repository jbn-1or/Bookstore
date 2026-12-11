#include <algorithm>
#include <cctype>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>

#include "Book.hpp"
#include "Log.hpp"
#include "Parser.hpp"
#include "Storage.hpp"
#include "Transaction.hpp"
#include "User.hpp"
#include "Utils.hpp"

int main() {
    std::ios::sync_with_stdio(false);
    UserManager UM;
    TransManager TM;
    AuditLog audit;
    UM.init_root();
    std::string input;
    while (readCommand(std::cin, input)) {
        const InputResult in = inputHandle(input);
        if (!in.valid) {
            std::cout << "Invalid\n";
            continue;
        }
        if (in.wordCount == 0) continue;
        if (in.wordCount == 1 && (in.words[0] == "quit" || in.words[0] == "exit")) break;
        const auto actor = UM.get_current_user_id();
        const int privilege = UM.get_current_privilege();
        const auto record = [&](const std::string& details) {
            audit.record(privilege, actor, in.words[0], details);
        };

        if (in.words[0] == "su") {
            if (in.wordCount == 2) {
                if (!checkUserID_or_Password(in.words[1]) 
                        || !UM.login(in.words[1], "")) {
                    std::cout << "Invalid\n";
                } else record(in.words[1]);
            } else if (in.wordCount == 3) {
                if (!checkUserID_or_Password(in.words[1]) 
                        || !checkUserID_or_Password(in.words[2]) 
                        || !UM.login(in.words[1], in.words[2])) {
                    std::cout << "Invalid\n";
                } else record(in.words[1]);
            } else {
                std::cout << "Invalid\n";
            }

        } else if (in.words[0] == "logout") {
            if (in.wordCount != 1 || UM.get_current_privilege() == 0 
                    || !UM.logout()) {
                std::cout << "Invalid\n";
            } else record("");

        } else if (in.words[0] == "register") {
            if (in.wordCount != 4 || !checkUserID_or_Password(in.words[1]) 
                    || !checkUserID_or_Password(in.words[2])
                    || !checkUsername(in.words[3])) {
                std::cout << "Invalid\n";
            } else if (!UM.register_user(in.words[1],in.words[2],1,in.words[3])) {
                std::cout << "Invalid\n";
            } else record(in.words[1]);

        } else if (in.words[0] == "passwd") {
            if (in.wordCount == 3 && UM.get_current_privilege() == 7) {
                if (!checkUserID_or_Password(in.words[1])
                        || !checkUserID_or_Password(in.words[2])
                        || !UM.change_password(in.words[1], "", in.words[2])) {
                    std::cout << "Invalid\n";
                } else record(in.words[1]);
            } else if (in.wordCount == 4) {
                if (UM.get_current_privilege() == 0 || !checkUserID_or_Password(in.words[1])
                        || !checkUserID_or_Password(in.words[2])
                        || !checkUserID_or_Password(in.words[3])
                        || !UM.change_password(in.words[1], in.words[2], in.words[3])) {
                    std::cout << "Invalid\n";      
                } else record(in.words[1]);
            } else {
                std::cout << "Invalid\n";
            }

        } else if (in.words[0] == "useradd") {
            if (in.wordCount != 5 || UM.get_current_privilege() < 3
                    || !checkUserID_or_Password(in.words[1])
                    || !checkUserID_or_Password(in.words[2])
                    || !checkPrivilege(in.words[3])
                    || !checkUsername(in.words[4])) {
                std::cout << "Invalid\n";
            } else if (!UM.create_user(in.words[1], in.words[2], in.words[3][0] - '0', in.words[4])) {
                    std::cout << "Invalid\n";
            } else record(in.words[1]);

        } else if (in.words[0] == "delete") {
            if (in.wordCount != 2 || UM.get_current_privilege() != 7
                    || !checkUserID_or_Password(in.words[1])) {
                std::cout << "Invalid\n";
            } else if (!UM.delete_user(in.words[1])) {
                std::cout << "Invalid\n";
            } else record(in.words[1]);

        } else if (in.words[0] == "show"
                   && (in.wordCount == 1 || (in.wordCount == 2 && in.words[1] != "finance"))) {
            if (UM.get_current_privilege() == 0) {
                std::cout << "Invalid\n";
            } else {
                if (in.wordCount == 1) {
                    if(!show_all()) {
                        std::cout << "\n";
                    }
                } else {
                    std::string value = {};
                    int type = parseInfo_show(in.words[1], value);
                    if (type == 0) {
                        std::cout << "Invalid\n";
                    } else if (type == 1) { //isbn
                        if (!print_book(value)) {
                            std::cout << "\n";
                        }
                    } else {
                        std::vector<std::string> isbns;
                        if (type == 2) findName(value, isbns);
                        else if (type == 3) findAuthor(value, isbns);
                        else findkeyW(value, isbns);
                        if (!print_books(isbns)) std::cout << '\n';
                    }
                }
            }
            
        } else if (in.words[0] == "buy") {
            Book bk = {};
            int num = 0;
            if (in.wordCount != 3 || UM.get_current_privilege() == 0
                    || !checkISBN(in.words[1]) || !checkQuantity(in.words[2], num)) {
                std::cout << "Invalid\n";
            } else {
                if (load_book(in.words[1], bk)) {  
                    Book newbk = bk;
                    if (newbk.decrease_quantity(num)) {
                        UM.update_book_stack(bk, newbk);
                        Transaction ta;
                        ta.quantity = num;
                        ta.type = true;
                        strcpy(ta.isbn, newbk.isbn);
                        std::strncpy(ta.operator_id, UM.get_current_user_id().c_str(), MAX_INDEX_LEN - 1);
                        ta.operator_id[MAX_INDEX_LEN - 1] = '\0';
                         ta.amount = bk.price * num;
                         TM.append(ta);
                         record(in.words[1] + " " + in.words[2]);
                         std::cout << ta.amount.format() << '\n';
                    } else {
                        std::cout << "Invalid\n";
                    }       
                } else {
                    std::cout << "Invalid\n";
                }
            }

        } else if (in.words[0] == "select") {
            Book bk;
            if (in.wordCount != 2 || !checkISBN(in.words[1]) || UM.get_current_privilege() < 3) {
                std::cout << "Invalid\n";
            } else if (load_book(in.words[1], bk)) {
                UM.select_book(bk);
                record(in.words[1]);
            } else {
                Book new_book(in.words[1]); //新建书
                update_book(new_book);
                UM.select_book(new_book);
                record(in.words[1]);
            }

        } else if (in.words[0] == "modify") {
            if (in.wordCount < 2 || in.wordCount > 6 || UM.get_current_privilege() < 3
                    || UM.has_selected.empty() || !UM.has_selected.back()) {
                std::cout << "Invalid\n";
            } else {
                Book old_book;
                UM.get_select_book(old_book);
                std::string changes[6]; // Indexed by the option type from parseInfo_modify.
                Money price;
                bool valid = true;
                // The setters write to disk, so validate every option before calling any of them.
                for (int i = 1; i < in.wordCount; ++i) {
                    std::string value;
                    const int type = parseInfo_modify(in.words[i], value);
                    if (type == 0 || !changes[type].empty()
                            || (type == 1 && (value == old_book.isbn || find_book(value)))
                            || (type == 5 && !checkPrice_or_TotalCost(value, price))) {
                        valid = false;
                        break;
                    }
                    changes[type] = value;
                }
                if (!valid) {
                    std::cout << "Invalid\n";
                } else {
                    Book bk = old_book;
                    if (!changes[2].empty()) bk.set_name(changes[2]);
                    if (!changes[3].empty()) bk.set_author(changes[3]);
                    if (!changes[4].empty()) bk.set_keyword(changes[4]);
                    if (!changes[5].empty()) bk.set_price(price);
                    if (!changes[1].empty()) bk.set_isbn(changes[1]);
                    UM.update_book_stack(old_book, bk);
                    record(std::string(old_book.isbn) + (changes[1].empty() ? "" : " -> " + changes[1]));
                }
            }

        } else if (in.words[0] == "import") {
            Book bk;
            int quan;
            Money cost;
            if (in.wordCount != 3 || UM.get_current_privilege() < 3 || UM.has_selected.empty() || !UM.has_selected.back()
                    || !checkQuantity(in.words[1], quan) || !checkPrice_or_TotalCost(in.words[2], cost, true)) {
                std::cout << "Invalid\n";
            } else {
                if (UM.get_select_book(bk)) {
                    Book newbk = bk;
                    if (newbk.increase_quantity(quan)) {
                        UM.update_book_stack(bk, newbk);
                        Transaction ta;
                        ta.quantity = quan;
                        ta.type = false;
                        strcpy(ta.isbn, bk.isbn);
                        std::strncpy(ta.operator_id, UM.get_current_user_id().c_str(), MAX_INDEX_LEN - 1);
                        ta.operator_id[MAX_INDEX_LEN - 1] = '\0';
                         ta.amount = cost;
                         TM.append(ta);
                         record(std::string(bk.isbn) + " " + in.words[1]);
                    } else {
                        std::cout << "Invalid\n";
                    }
                } else {
                    std::cout << "Invalid\n";
                }
            }
        } else if ((in.words[0] == "show" && in.wordCount > 1 && in.words[1] == "finance")) {
            int num;
            if (UM.get_current_privilege() != 7) {
                std::cout << "Invalid\n";
            } else if (in.wordCount == 2) {
                TM.show_all();
            } else if (in.wordCount == 3 && checkQuantity(in.words[2], num)) {
                if (!TM.show_recent(num)) {
                    std::cout << "Invalid\n";
                }
            } else {
                std::cout << "Invalid\n";
            }
        } else if (in.words[0] == "log") {
            if (privilege == 7 && in.wordCount == 1) {
                audit.report(false);
                TM.report();
            } else std::cout << "Invalid\n";
        } else if (in.words[0] == "report") {
            if (privilege == 7 && in.wordCount == 2 && in.words[1] == "finance") {
                TM.report();
            } else if (privilege == 7 && in.wordCount == 2 && in.words[1] == "employee") {
                audit.report(true);
            } else std::cout << "Invalid\n";
        } else {
            std::cout << "Invalid\n";
        }
    }
    return 0;
}
