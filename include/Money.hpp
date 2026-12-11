#pragma once

#include <algorithm>
#include <cstdint>
#include <string>

struct Money {
    // Twelve fractional digits cover every input of at most 13 characters.
    using Wide = unsigned __int128;
    static constexpr std::uint64_t scale = 1000000000000ULL;
    Wide whole = 0;
    std::uint64_t fraction = 0;

    static Money from_cents(std::uint64_t cents) {
        Money result;
        result.whole = cents / 100;
        result.fraction = (cents % 100) * (scale / 100);
        return result;
    }

    Money& operator+=(const Money& other) {
        fraction += other.fraction;
        whole += other.whole + fraction / scale;
        fraction %= scale;
        return *this;
    }

    Money operator-(const Money& other) const {
        Money result = *this;
        if (fraction < other.fraction) {
            --result.whole;
            result.fraction += scale;
        }
        result.whole -= other.whole;
        result.fraction -= other.fraction;
        return result;
    }

    Money operator*(unsigned int quantity) const {
        const Wide partial = Wide(fraction) * quantity;
        Money result;
        result.whole = whole * quantity + partial / scale;
        result.fraction = partial % scale;
        return result;
    }

    std::string format() const {
        const auto cents = (fraction + scale / 200) / (scale / 100);
        Wide dollars = whole + cents / 100;
        std::string text;
        do {
            text.push_back(static_cast<char>('0' + dollars % 10));
            dollars /= 10;
        } while (dollars);
        std::reverse(text.begin(), text.end());
        text.push_back('.');
        text.push_back(static_cast<char>('0' + cents / 10 % 10));
        text.push_back(static_cast<char>('0' + cents % 10));
        return text;
    }
};
