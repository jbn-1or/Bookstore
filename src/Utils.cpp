#include "Utils.hpp"
#include "Storage.hpp"

#include <algorithm>
#include <cctype>
#include <limits>
#include <string>
#include <vector>

bool checkUserID_or_Password(const std::string & input) {
    if (input.size() > 30) {
        return false;
    }
    for (char c : input) {
        if (!(std::isalnum(static_cast<char>(c)) || c == '_')) { //数字字母下划线
            return false;
        }
    }
    return true;
}

bool checkUsername(const std::string & input) {
    if (input.size() > 30) {
        return false;
    }
    for (char c : input) {
        if (!std::isprint(static_cast<char>(c))) { //可见字符
            return false;
        }
    }
    return true;
}

bool checkPrivilege(const std::string & input) {
    if (input.size() > 1) {
        return false;
    }
    for (char c : input) {
        int num = static_cast<char>(c) - '0';
        if (!(num == 1 || num == 3 || num ==7)) { //数字
            return false;
        }
    }
    return true;
}

bool checkISBN(const std::string & input) {
    if (input.empty() || input.size() > 20) {
        return false;
    }
    for (char c : input) {
        if (!std::isprint(static_cast<char>(c))) { //可见字符
            return false;
        }
    }
    return true;
}

bool checkBookName_or_Author(const std::string & input) {
    if (input.size() > 60) {
        return false;
    }
    for (char c : input) {
        char ch = static_cast<char>(c);
        if (! ((ch >= 33 && ch <= 126) && (ch != '"'))) {
            return false;
        }
    }
    return true;
}

bool checkKeyword(const std::string & input, std::vector<std::string> *keywords) {
    if (input.empty() || !checkBookName_or_Author(input)) return false;

    std::vector<std::string> parts;
    std::size_t start = 0;
    while (true) {
        const std::size_t end = input.find('|', start);
        const std::string part = input.substr(start, end - start);
        if (part.empty() || std::find(parts.begin(), parts.end(), part) != parts.end()) {
            return false;
        }
        parts.push_back(part);
        if (end == std::string::npos) break;
        start = end + 1;
    }
    if (keywords) keywords->swap(parts);
    return true;
}

bool checkQuantity(const std::string & input, int & num) {
    if (input.empty() || input.size() > 10) {
        return false;
    }
    num = 0;
    for (char c : input) {
        char ch = static_cast<char>(c) - '0';
        if (ch < 0 || ch > 9 || num > (std::numeric_limits<int>::max() - ch) / 10) {
            return false;
        }
        num = num * 10 + ch;
    }
    return true;
}

bool checkPrice_or_TotalCost(const std::string & input, Money & num, bool requirePositive) {
    if (input.empty() || input.size() > 13) return false;
    Money parsed;
    bool hasDot = false;
    bool hasDigit = false;
    std::uint64_t place = Money::scale;
    for (char c : input) {
        if (c == '.') {
            if (hasDot) return false;
            hasDot = true;
            continue;
        }
        if (c < '0' || c > '9') return false;
        const unsigned int digit = c - '0';
        hasDigit = true;
        if (!hasDot) {
            parsed.whole = parsed.whole * 10 + digit;
        } else {
            place /= 10;
            parsed.fraction += digit * place;
        }
    }
    if (!hasDigit || (requirePositive && parsed.whole == 0 && parsed.fraction == 0)) return false;
    num = parsed;
    return true;
}

namespace {
template<class Entry, class IndexBook>
std::string prepare_index(const std::string& path, IndexBook index_book) {
    if (std::ifstream(path).good()) return path;

    const auto temporary = path + ".tmp.data";
    std::remove(temporary.c_str());
    {
        BlockListManager<Entry> index(temporary, MAX_INDEX_LEN, MAX_ENTRIES_PER_BLOCK);
        for_each_book([&](const Book& book) { index_book(index, book); });
    }
    if (std::rename(temporary.c_str(), path.c_str()) != 0) {
        throw std::runtime_error("Unable to rebuild " + path);
    }
    return path;
}

BlockListManager<KeyW_to_ISBN>& keyword_index() {
    static BlockListManager<KeyW_to_ISBN> index(
        prepare_index<KeyW_to_ISBN>("Keyword-ISBN-V2.data", [](BlockListManager<KeyW_to_ISBN>& target, const Book& book) {
            const std::string keywords(book.keyword);
            std::size_t start = 0;
            while (start < keywords.size()) {
                const auto end = keywords.find('|', start);
                if (end != start) target.insertEntry(KeyW_to_ISBN(keywords.substr(start, end - start), book.isbn));
                if (end == std::string::npos) break;
                start = end + 1;
            }
        }), MAX_INDEX_LEN, MAX_ENTRIES_PER_BLOCK);
    return index;
}

BlockListManager<Name_to_ISBN>& name_index() {
    static BlockListManager<Name_to_ISBN> index(
        prepare_index<Name_to_ISBN>("Name-ISBN-V2.data", [](BlockListManager<Name_to_ISBN>& target, const Book& book) {
            if (book.name[0]) target.insertEntry(Name_to_ISBN(book.name, book.isbn));
        }), MAX_INDEX_LEN, MAX_ENTRIES_PER_BLOCK);
    return index;
}

BlockListManager<Author_to_ISBN>& author_index() {
    static BlockListManager<Author_to_ISBN> index(
        prepare_index<Author_to_ISBN>("Author-ISBN-V2.data", [](BlockListManager<Author_to_ISBN>& target, const Book& book) {
            if (book.author[0]) target.insertEntry(Author_to_ISBN(book.author, book.isbn));
        }), MAX_INDEX_LEN, MAX_ENTRIES_PER_BLOCK);
    return index;
}
} // namespace

KeyW_to_ISBN::KeyW_to_ISBN(const std::string & kw, const std::string & i) {
    std::strncpy(keyW, kw.c_str(), MAX_INDEX_LEN - 1);
    keyW[MAX_INDEX_LEN - 1] = '\0';
    std::strncpy(ISBN, i.c_str(), MAX_INDEX_LEN - 1);
    ISBN[MAX_INDEX_LEN - 1] = '\0';
}

std::string KeyW_to_ISBN::get_index() const {
    return std::string(keyW);
}

bool KeyW_to_ISBN::operator< (const KeyW_to_ISBN & other) const {
    if (this->get_index() != other.get_index())
    {
        return this->get_index() < other.get_index();
    } else return std::string(this->ISBN) < std::string(other.ISBN);
}

bool KeyW_to_ISBN::operator== (const KeyW_to_ISBN & other) const {
    std::string tmp1(this->ISBN);
    std::string tmp2(other.ISBN);
    if (this->get_index() == other.get_index() && tmp1 == tmp2) {
        return true;
    } else {
        return false;
    }
}

bool findkeyW(const std::string & kw, std::vector<std::string> &ISBNs) {
    std::vector<KeyW_to_ISBN> KIs;
    ISBNs.clear();
    KIs.clear();
    keyword_index().findEntry(kw, KIs);
    for (const auto& match : KIs) {
        ISBNs.push_back(match.ISBN);
    }
    return !KIs.empty();
}

void updateKI(const KeyW_to_ISBN & ki) {
    keyword_index().insertEntry(ki);
}

void deleteKI(const KeyW_to_ISBN & ki) {
    keyword_index().deleteEntry(ki);
}

Name_to_ISBN::Name_to_ISBN(const std::string &na, const std::string &i) {
    std::strncpy(Name, na.c_str(), MAX_INDEX_LEN - 1);
    Name[MAX_INDEX_LEN - 1] = '\0';
    std::strncpy(ISBN, i.c_str(), MAX_INDEX_LEN - 1);
    ISBN[MAX_INDEX_LEN - 1] = '\0';
}

std::string Name_to_ISBN::get_index() const {
    return std::string(Name);
}

bool Name_to_ISBN::operator< (const Name_to_ISBN &other) const {
    if (this->get_index() != other.get_index())
    {
        return this->get_index() < other.get_index();
    } else return std::string(this->ISBN) < std::string(other.ISBN);
}

bool Name_to_ISBN::operator== (const Name_to_ISBN &other) const {
    std::string tmp1(this->ISBN);
    std::string tmp2(other.ISBN);
    if (this->get_index() == other.get_index() && tmp1 == tmp2) {
        return true;
    } else {
        return false;
    }
}

bool findName(const std::string &na, std::vector<std::string> &ISBNs) {
    std::vector<Name_to_ISBN> NIs;
    ISBNs.clear();
    NIs.clear();
    name_index().findEntry(na, NIs);
    for (const auto& match : NIs) {
        ISBNs.push_back(match.ISBN);
    }
    return !NIs.empty();
}

void updateNI(const Name_to_ISBN &ni) {
    name_index().insertEntry(ni);
}

void deleteNI(const Name_to_ISBN &ni) {
    name_index().deleteEntry(ni);
}

void show_all_name() {
    name_index().printAllEntries();
}

Author_to_ISBN::Author_to_ISBN(const std::string &au, const std::string &i) {
    std::strncpy(Author, au.c_str(), MAX_INDEX_LEN - 1);
    Author[MAX_INDEX_LEN - 1] = '\0';
    std::strncpy(ISBN, i.c_str(), MAX_INDEX_LEN - 1);
    ISBN[MAX_INDEX_LEN - 1] = '\0';
}

std::string Author_to_ISBN::get_index() const {
    return std::string(Author);
}

bool Author_to_ISBN::operator< (const Author_to_ISBN &other) const {
    if (this->get_index() != other.get_index())
    {
        return this->get_index() < other.get_index();
    } else return std::string(this->ISBN) < std::string(other.ISBN);
}

bool Author_to_ISBN::operator== (const Author_to_ISBN &other) const {
    std::string tmp1(this->ISBN);
    std::string tmp2(other.ISBN);
    if (this->get_index() == other.get_index() && tmp1 == tmp2) {
        return true;
    } else {
        return false;
    }
}

bool findAuthor(const std::string &au, std::vector<std::string> &ISBNs) {
    std::vector<Author_to_ISBN> AIs;
    ISBNs.clear();
    AIs.clear();
    author_index().findEntry(au, AIs);
    for (const auto& match : AIs) {
        ISBNs.push_back(match.ISBN);
    }
    return !AIs.empty();
}

void updateAI(const Author_to_ISBN &ai) {
    author_index().insertEntry(ai);
}

void deleteAI(const Author_to_ISBN &ai) {
    author_index().deleteEntry(ai);
}
