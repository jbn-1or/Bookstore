#include "Transaction.hpp"

#include <cstdio>
#include <stdexcept>

namespace {
struct LegacyTransaction {
    bool type;
    char isbn[MAX_INDEX_LEN];
    int quantity;
    long long amount;
    char operator_id[MAX_INDEX_LEN];
};
} // namespace

TransManager::TransManager() {
    const std::string path = "FinanceV2.data";
    if (!std::ifstream(path).good()) migrate("Transfer.data", path);
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file.open(path, std::ios::in | std::ios::out | std::ios::binary | std::ios::ate);
    const std::streamoff bytes = file.tellg();
    if (bytes % sizeof(Record) != 0) throw std::runtime_error("Incomplete transaction record");
    size = bytes / sizeof(Record);
    if (size != 0) totals = read(size - 1).totals;
}

void TransManager::migrate(const std::string& legacy_path, const std::string& path) {
    const std::string temporary = path + ".tmp.data";
    std::ifstream legacy(legacy_path, std::ios::binary);
    file.exceptions(std::ios::failbit | std::ios::badbit);
    file.open(temporary, std::ios::out | std::ios::binary | std::ios::trunc);
    if (legacy) {
        legacy.seekg(5 * sizeof(int));
        LegacyTransaction entry;
        while (legacy.read(reinterpret_cast<char*>(&entry), sizeof(entry))) {
            Transaction transaction;
            transaction.type = entry.type;
            transaction.quantity = entry.quantity;
            const auto amount = static_cast<std::uint64_t>(entry.amount);
            transaction.amount = Money::from_cents(entry.amount < 0 ? 0 - amount : amount);
            std::memcpy(transaction.isbn, entry.isbn, sizeof(transaction.isbn));
            std::memcpy(transaction.operator_id, entry.operator_id, sizeof(transaction.operator_id));
            append(transaction);
        }
        if (!legacy.eof() || legacy.gcount() != 0) throw std::runtime_error("Incomplete legacy transaction record");
    }
    file.close();
    if (std::rename(temporary.c_str(), path.c_str()) != 0) throw std::runtime_error("Unable to migrate transactions");
}

TransManager::Record TransManager::read(std::streamoff index) {
    file.seekg(index * static_cast<std::streamoff>(sizeof(Record)));
    Record record;
    file.read(reinterpret_cast<char*>(&record), sizeof(record));
    return record;
}

void TransManager::append(const Transaction& transaction) {
    if (transaction.type) totals.income += transaction.amount;
    else totals.expense += transaction.amount;
    // Prefix totals keep both finance queries constant-time after a restart.
    const Record record{transaction, totals};
    file.seekp(size * static_cast<std::streamoff>(sizeof(Record)));
    file.write(reinterpret_cast<const char*>(&record), sizeof(record));
    file.flush();
    ++size;
}

void TransManager::print(const Totals& value) {
    std::cout << "+ " << value.income.format() << " - " << value.expense.format() << '\n';
}

void TransManager::show_all() const {
    print(totals);
}

bool TransManager::show_recent(int count) {
    if (count == 0) {
        std::cout << '\n';
    } else if (count < 0 || count > size) {
        return false;
    } else if (count == size) {
        show_all();
    } else {
        const auto previous = read(size - count - 1).totals;
        print({totals.income - previous.income, totals.expense - previous.expense});
    }
    return true;
}

void TransManager::report() {
    std::cout << "Type\tOperator\tISBN\tQuantity\tAmount\n";
    for (std::streamoff i = 0; i < size; ++i) {
        const auto transaction = read(i).transaction;
        std::cout << (transaction.type ? "buy" : "import") << '\t'
                  << transaction.operator_id << '\t' << transaction.isbn << '\t'
                  << transaction.quantity << '\t' << transaction.amount.format() << '\n';
    }
    show_all();
}
