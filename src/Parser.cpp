#include "Parser.hpp"
#include "Utils.hpp"
#include <istream>

bool readCommand(std::istream& input, std::string& line) {
    line.clear();
    const std::istream::sentry ready(input, true);
    if (!ready) return false;
    using Traits = std::istream::traits_type;
    while (true) {
        const auto c = input.rdbuf()->sbumpc();
        if (Traits::eq_int_type(c, Traits::eof())) {
            input.setstate(std::ios::eofbit);
            return !line.empty();
        }
        if (c == '\n' || c == '\r') return true; // The LF after CR has no command to execute.
        line.push_back(Traits::to_char_type(c));
    }
}

InputResult inputHandle(const std::string& input) {
    InputResult result;
    const std::size_t end = input.size();

    std::size_t i = 0;
    while (i < end) {
        if (input[i] == ' ') {
            ++i;
            continue;
        }
        if (result.wordCount == 10) {
            result.valid = false;
            break;
        }
        const std::size_t start = i;
        while (i < end && input[i] != ' ') {
            if (input[i] < '!' || input[i] > '~') {
                result.valid = false;
                return result;
            }
            ++i;
        }
        result.words[result.wordCount++] = input.substr(start, i - start);
    }
    return result;
}

namespace {
int parseBookOption(const std::string& input, std::string& value, bool modifying) {
    if (input.compare(0, 6, "-ISBN=") == 0) {
        value = input.substr(6);
        return checkISBN(value) ? 1 : 0;
    }
    if (modifying && input.compare(0, 7, "-price=") == 0) {
        value = input.substr(7);
        return value.empty() ? 0 : 5;
    }

    int type;
    std::size_t start;
    if (input.compare(0, 7, "-name=\"") == 0) {
        type = 2;
        start = 7;
    } else if (input.compare(0, 9, "-author=\"") == 0) {
        type = 3;
        start = 9;
    } else if (input.compare(0, 10, "-keyword=\"") == 0) {
        type = 4;
        start = 10;
    } else {
        return 0;
    }

    if (input.size() <= start + 1 || input.back() != '"') {
        return 0;
    }
    value = input.substr(start, input.size() - start - 1);
    if (type == 4) {
        if (!modifying && value.find('|') != std::string::npos) return 0;
        return checkKeyword(value) ? type : 0;
    }
    return checkBookName_or_Author(value) ? type : 0;
}
} // namespace

int parseInfo_show(const std::string& input, std::string& value) {
    return parseBookOption(input, value, false);
}

int parseInfo_modify(const std::string& input, std::string& value) {
    return parseBookOption(input, value, true);
}
