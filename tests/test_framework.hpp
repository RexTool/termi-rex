#pragma once

#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace termi_rex::test {

struct TestCase {
    std::string name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> cases;
    return cases;
}

struct Registrar {
    Registrar(std::string name, std::function<void()> fn) {
        registry().push_back(TestCase{std::move(name), std::move(fn)});
    }
};

class AssertionFailure : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

inline void fail(const char* file, int line, const std::string& msg) {
    std::ostringstream oss;
    oss << file << ":" << line << ": " << msg;
    throw AssertionFailure(oss.str());
}

}  // namespace termi_rex::test

#define TR_CONCAT_IMPL(a, b) a##b
#define TR_CONCAT(a, b) TR_CONCAT_IMPL(a, b)

#define TEST(name)                                                          \
    static void TR_CONCAT(test_fn_, __LINE__)();                            \
    static ::termi_rex::test::Registrar TR_CONCAT(test_reg_, __LINE__)(     \
        #name, &TR_CONCAT(test_fn_, __LINE__));                             \
    static void TR_CONCAT(test_fn_, __LINE__)()

#define EXPECT_TRUE(cond)                                                   \
    do {                                                                    \
        if (!(cond)) {                                                      \
            ::termi_rex::test::fail(__FILE__, __LINE__,                     \
                std::string("Expected true: ") + #cond);                    \
        }                                                                   \
    } while (false)

#define EXPECT_FALSE(cond) EXPECT_TRUE(!(cond))

#define EXPECT_EQ(a, b)                                                     \
    do {                                                                    \
        const auto& _va = (a);                                              \
        const auto& _vb = (b);                                              \
        if (!(_va == _vb)) {                                                \
            std::ostringstream _oss;                                        \
            _oss << "Expected " << #a << " == " << #b;                      \
            ::termi_rex::test::fail(__FILE__, __LINE__, _oss.str());        \
        }                                                                   \
    } while (false)

#define EXPECT_NE(a, b)                                                     \
    do {                                                                    \
        const auto& _va = (a);                                              \
        const auto& _vb = (b);                                              \
        if (_va == _vb) {                                                   \
            std::ostringstream _oss;                                        \
            _oss << "Expected " << #a << " != " << #b;                      \
            ::termi_rex::test::fail(__FILE__, __LINE__, _oss.str());        \
        }                                                                   \
    } while (false)
