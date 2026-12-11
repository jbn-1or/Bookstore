#pragma once

#include "Money.hpp"
#include "Storage.hpp"

struct Transaction {
    bool type = false; // true for a sale, false for a purchase from a supplier
    char isbn[MAX_INDEX_LEN] = {};
    int quantity = 0;
    Money amount;
    char operator_id[MAX_INDEX_LEN] = {};
};

class TransManager {
    struct Totals {
        Money income;
        Money expense;
    };

    struct Record {
        Transaction transaction;
        Totals totals;
    };

    std::fstream file;
    std::streamoff size = 0;
    Totals totals;

    Record read(std::streamoff index);
    void migrate(const std::string& legacy_path, const std::string& path);
    static void print(const Totals& totals);

public:
    TransManager();
    void append(const Transaction& transaction);
    void show_all() const;
    bool show_recent(int count);
    void report();
};
