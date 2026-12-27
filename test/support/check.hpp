#pragma once

#include <cstdint>
#include <exception>
#include <functional>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

/*
 * The smallest test runner that does the job, so that the tests need nothing but g++.
 *
 *   TEST(what_should_happen) { CHECK(...); CHECK_EQ(actual, expected); }
 */
namespace check {
    struct Test {
        const char *name;
        std::function<void()> run;
    };
    inline std::vector<Test> tests;
    inline int failures = 0;

    struct Register {
        Register(const char *name, std::function<void()> run) { tests.push_back({ name, run }); }
    };

    inline void fail(const char *file, int line, const std::string &message) {
        // One broken loop should not bury everything else.
        if (++failures <= 20)
            std::cout << "  " << file << ":" << line << ": " << message << "\n";
    }

    template <typename T> std::string show(const T &value) {
        std::ostringstream out;
        if constexpr (std::is_enum_v<T>)
            out << (int64_t)value;
        else if constexpr (std::is_same_v<T, uint8_t>)
            out << (int)value;
        else
            out << value;
        return out.str();
    }
    template <> inline std::string show(const std::vector<uint8_t> &bytes) {
        std::ostringstream out;
        out << bytes.size() << " bytes:" << std::hex << std::setfill('0');
        for (size_t i = 0; i < bytes.size() && i < 40; i++)
            out << " " << std::setw(2) << (int)bytes[i];
        return out.str();
    }

    inline int run_all() {
        for (const Test &test : tests) {
            const int failures_before = failures;
            try {
                test.run();
            } catch (const std::exception &error) {
                fail(test.name, 0, std::string("stopped by an exception: ") + error.what());
            }
            std::cout << (failures == failures_before ? "ok    " : "FAIL  ") << test.name << "\n";
        }
        std::cout << tests.size() << " tests, " << failures << " failed checks\n";
        return failures == 0 ? 0 : 1;
    }
}

#define TEST(name)                                                                                 \
    static void name();                                                                            \
    static check::Register register_##name(#name, name);                                           \
    static void name()

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition))                                                                          \
            check::fail(__FILE__, __LINE__, "not true: " #condition);                              \
    } while (0)

#define CHECK_EQ(actual, expected)                                                                 \
    do {                                                                                           \
        const auto actual_value = (actual);                                                        \
        const auto expected_value = (expected);                                                    \
        if (!(actual_value == expected_value))                                                     \
            check::fail(                                                                           \
                __FILE__,                                                                          \
                __LINE__,                                                                          \
                #actual " is " + check::show(actual_value) + ", expected " +                       \
                    check::show(expected_value)                                                    \
            );                                                                                     \
    } while (0)
