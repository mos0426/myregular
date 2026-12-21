#include <string>
#include <gtest/gtest.h>

#include "compile.hpp"
#include "parse.hpp"

TEST(CompileTest, Concatenation){
    {
        std::string expression = "123456789";
        std::string_view sv = expression;
        auto ast = parse(sv);
        auto nfa = compile_to_nfa(*ast.get());
        std::string a_str = "123456789";
        for (auto c: a_str) nfa.consume(c);
        ASSERT_TRUE(nfa.check());
        auto dfa = nfa_to_dfa(nfa, false);
        for (auto c: a_str) dfa.consume(c);
        ASSERT_TRUE(dfa.check());
        auto minimization_dfa = minimize_dfa(dfa);
        for (auto c : a_str) minimization_dfa.consume(c);
        ASSERT_TRUE(minimization_dfa.check());
    }

}


TEST(CompileTest, Plus){
    std::string expression = "a+";
    std::string_view sv = expression;
    auto ast = parse(sv);
    auto nfa = compile_to_nfa(*ast.get());
    auto dfa = nfa_to_dfa(nfa, false);
    auto minimization_dfa = minimize_dfa(dfa);
    std::string a_str = "aa";

    for (auto c: a_str){
        nfa.consume(c);
        dfa.consume(c);
        minimization_dfa.consume(c);
    }
    ASSERT_TRUE(nfa.check());
    ASSERT_TRUE(dfa.check());
    ASSERT_TRUE(dfa.check());
    nfa.reset();
    std::string a_str2 = "";
    for (auto c: a_str2) nfa.consume(c);
    ASSERT_FALSE(nfa.check());
}


TEST(CompileTest, Star){
    std::string expression = "a*";
    std::string_view sv = expression;
    auto ast = parse(sv);
    auto nfa = compile_to_nfa(*ast.get());
    auto dfa = nfa_to_dfa(nfa, false);
    auto minimization_dfa = minimize_dfa(dfa);
    std::string a_str = "aa";
    for (auto c: a_str){
        nfa.consume(c);
        dfa.consume(c);
        minimization_dfa.consume(c);
    }
    ASSERT_TRUE(nfa.check());
    ASSERT_TRUE(dfa.check());
    ASSERT_TRUE(minimization_dfa.check());
    nfa.reset();
    dfa.reset();
    minimization_dfa.reset();
    std::string a_str2 = "";
    for (auto c: a_str2){
        nfa.consume(c);
        dfa.consume(c);
        minimization_dfa.consume(c);
    }
    ASSERT_TRUE(nfa.check());
    ASSERT_TRUE(dfa.check());
    ASSERT_TRUE(minimization_dfa.check());
    nfa.reset();
    dfa.reset();
    minimization_dfa.reset();
    std::string a_str3 = "aab";
    for (auto c: a_str3){
        nfa.consume(c);
        dfa.consume(c);
        minimization_dfa.consume(c);
    } 
    ASSERT_FALSE(nfa.check());
    ASSERT_FALSE(dfa.check());
    ASSERT_FALSE(minimization_dfa.check());
}


TEST(CompileTest, Union){
    std::string expression = "0|2|3|4|5|6|7|8|9";
    std::string_view sv = expression;
    auto ast = parse(sv);
    auto nfa = compile_to_nfa(*ast.get());
    auto dfa = nfa_to_dfa(nfa, false);
    auto minimization_dfa = minimize_dfa(dfa);
    std::string a_str = "5";
    for (auto c: a_str){
        nfa.consume(c);
        dfa.consume(c);
        minimization_dfa.consume(c);
    } 
    ASSERT_TRUE(nfa.check());
    ASSERT_TRUE(dfa.check());
    ASSERT_TRUE(minimization_dfa.check());
}


TEST(CompileTest, CharClass){
    {
        std::string expression = "[0123456789]";
        std::string_view sv = expression;
        auto ast = parse(sv);
        auto nfa = compile_to_nfa(*ast.get());
        auto dfa = nfa_to_dfa(nfa, false);
        auto minimization_dfa = minimize_dfa(dfa);
        std::string a_str = "0123456789";
        for (auto c: a_str) {
            nfa.consume(c);
            dfa.consume(c);
            minimization_dfa.consume(c);
            ASSERT_TRUE(nfa.check());
            ASSERT_TRUE(dfa.check());
            ASSERT_TRUE(minimization_dfa.check());
            nfa.reset();
            dfa.reset();
            minimization_dfa.reset();
        }
    }

    {
        std::string expression = "[a-z]";
        std::string_view sv = expression;
        auto ast = parse(sv);
        auto nfa = compile_to_nfa(*ast.get());
        auto dfa = nfa_to_dfa(nfa, false);
        auto minimization_dfa = minimize_dfa(dfa);
        std::string a_str = "h";
        for (auto c: a_str){
            nfa.consume(c);
            dfa.consume(c);
            minimization_dfa.consume(c);
        } 
        ASSERT_TRUE(nfa.check());
        ASSERT_TRUE(dfa.check());
        ASSERT_TRUE(minimization_dfa.check());
        nfa.reset();
        dfa.reset();
        minimization_dfa.reset();
        nfa.consume('-'), dfa.consume('-'), minimization_dfa.consume('-');
        ASSERT_FALSE(nfa.check());
        ASSERT_FALSE(dfa.check());
        ASSERT_FALSE(minimization_dfa.check());
    }

    {
        std::string expression = "[a-]";
        std::string_view sv = expression;
        auto ast = parse(sv);
        auto nfa = compile_to_nfa(*ast.get());
        auto dfa = nfa_to_dfa(nfa, false);
        auto minimization_dfa = minimize_dfa(dfa);
        nfa.consume('-'), dfa.consume('-'), minimization_dfa.consume('-');
        ASSERT_TRUE(nfa.check());
        ASSERT_TRUE(dfa.check());
        ASSERT_TRUE(minimization_dfa.check());
    }

    {
        std::string expression = "[^0-9a-zA-]";
        std::string_view sv = expression;
        auto ast = parse(sv);
        auto nfa = compile_to_nfa(*ast.get());
        auto dfa = nfa_to_dfa(nfa, false);
        auto minimization_dfa = minimize_dfa(dfa);
        nfa.consume('中');
        dfa.consume('文');
        minimization_dfa.consume('字');
        ASSERT_TRUE(nfa.check());
        ASSERT_TRUE(dfa.check());
        ASSERT_TRUE(minimization_dfa.check());
    }
}


TEST(CompileTest, Repetition){
    {
        std::string expression = "(123){3}";
        std::string_view sv = expression;
        auto ast = parse(sv);
        auto nfa = compile_to_nfa(*ast.get());
        auto dfa = nfa_to_dfa(nfa, false);
        auto minimization_dfa = minimize_dfa(dfa);
        std::string a_str = "123123123";
        for (auto c: a_str){
            nfa.consume(c);
            dfa.consume(c);
            minimization_dfa.consume(c);
        } 
        ASSERT_TRUE(nfa.check());
        ASSERT_TRUE(dfa.check());
        ASSERT_TRUE(minimization_dfa.check());
        nfa.reset(), dfa.reset(), minimization_dfa.reset();
        a_str = "123123";
        for (auto c: a_str){
            nfa.consume(c);
            dfa.consume(c);
            minimization_dfa.consume(c);
        } 
        ASSERT_FALSE(nfa.check());
        ASSERT_FALSE(dfa.check());
        ASSERT_FALSE(minimization_dfa.check());
    }

    {
        std::string expression = "(123){0,}";
        std::string_view sv = expression;
        auto ast = parse(sv);
        auto nfa = compile_to_nfa(*ast.get());
        auto dfa = nfa_to_dfa(nfa, false);
        auto minimization_dfa = minimize_dfa(dfa);
        std::string a_str = "123123123";
        for (auto c: a_str){
            nfa.consume(c);
            dfa.consume(c);
            minimization_dfa.consume(c);
        }  
        ASSERT_TRUE(nfa.check());
        ASSERT_TRUE(dfa.check());
        ASSERT_TRUE(minimization_dfa.check());
        nfa.reset(), dfa.reset(), minimization_dfa.reset();
        a_str = "123123";
        for (auto c: a_str){
            nfa.consume(c);
            dfa.consume(c);
            minimization_dfa.consume(c);
        } 
        ASSERT_TRUE(nfa.check());
        ASSERT_TRUE(dfa.check());
        ASSERT_TRUE(minimization_dfa.check());
    }

}


TEST(CompileTest, Escape){
    {
        std::string expression = R"([+\-]?[0-9]+(\.[0-9]+)?-\w-\W-\a-\s-\S-\d-\D-\l-\u-)";
        std::string_view sv = expression;
        auto ast = parse(sv);
        auto nfa = compile_to_nfa(*ast.get());
        auto dfa = nfa_to_dfa(nfa);
        std::string a_str = R"(3.1415926-a-\-d- -a-1-a-a-A-)";
        for (auto c: a_str){
            nfa.consume(c);
            dfa.consume(c);
        }
        ASSERT_TRUE(nfa.check());
        ASSERT_TRUE(dfa.check());

        nfa.reset(), dfa.reset();
        a_str = R"(+3.1415926-F- -G- -$-2-f-g-G-)";
        for (auto c: a_str){
            nfa.consume(c);
            dfa.consume(c);
        }
        ASSERT_TRUE(nfa.check());
        ASSERT_TRUE(dfa.check());

        nfa.reset(), dfa.reset();
        a_str = R"(-10086-6-.-z- -&-3-&-c-C-)";
        int a = 1;
        for (auto c: a_str){
            assert(true);
            ++a;
            nfa.consume(c), dfa.consume(c);
        }
        ASSERT_TRUE(nfa.check());
        ASSERT_TRUE(dfa.check());
    }
}


TEST(CompileTest, Basic){
    {
        std::string expression = R"((0|1|2|3|4|5|6|7|8|9)+\.(0|1|2|3|4|5|6|7|8|9)+)";
        std::string_view sv = expression;
        std::string expression2 = R"([0123456789]+\.[0123456789]+)";
        std::string_view sv2 = expression2;
        
        auto ast = parse(sv), ast2 = parse(sv2);
        NFA nfa = compile_to_nfa(*ast.get()), nfa2 = compile_to_nfa(*ast2.get());
        DFA dfa = nfa_to_dfa(nfa), dfa2 = nfa_to_dfa(nfa2);
        std::string a_str = "3.1415926";
        for (auto c: a_str){
            nfa.consume(c);
            nfa2.consume(c);
            dfa.consume(c);
            dfa2.consume(c);
        }
        ASSERT_TRUE(nfa.check());
        ASSERT_TRUE(nfa2.check());
        ASSERT_TRUE(dfa.check());
        ASSERT_TRUE(dfa2.check());
    }
}

