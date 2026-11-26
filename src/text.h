#pragma once

#include <string>

// Whitespace (space, tab, CR, LF) stripped from both ends of `value`.
inline std::string trim(const std::string& value) {
    size_t begin = 0;
    size_t end = value.size();
    while (begin < end &&
           (value[begin] == ' ' || value[begin] == '\t' ||
            value[begin] == '\n' || value[begin] == '\r')) {
        ++begin;
    }
    while (end > begin &&
           (value[end - 1] == ' ' || value[end - 1] == '\t' ||
            value[end - 1] == '\n' || value[end - 1] == '\r')) {
        --end;
    }
    return value.substr(begin, end - begin);
}
