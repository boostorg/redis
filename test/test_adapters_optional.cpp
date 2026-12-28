//
// Copyright (c) 2026 Marcelo Zimbres Silva (mzimbres@gmail.com),
// Ruben Perez Hidalgo (rubenperez038 at gmail dot com)
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

#include <boost/redis/adapter/adapt.hpp>
#include <boost/redis/adapter/result.hpp>
#include <boost/redis/error.hpp>
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/resp3/type.hpp>
#include <boost/redis/response.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/system/error_code.hpp>

#include "adapter_utils.hpp"
#include "std_operators.hpp"

#include <array>
#include <iostream>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

using namespace boost::redis;
using namespace std::literals;
using boost::redis::test::check_parse_error;
using boost::redis::test::custom_value;
using boost::redis::test::parse_and_check;

// std::optional<T> can be used with any T that is supported by the adapters
// (scalars, custom types and containers). A RESP3 NULL yields an empty optional.
// Optionals as container elements are tested with each container type.

namespace {

// optional<T> works, and the usual conversions apply
void test_success()
{
   // ints
   parse_and_check<std::optional<int>>(":42\r\n"sv, 42);
   parse_and_check<std::optional<int>>("+42\r\n"sv, 42);
   parse_and_check<std::optional<int>>("$2\r\n42\r\n"sv, 42);

   // doubles
   parse_and_check<std::optional<double>>(",4.2\r\n"sv, 4.2);
   parse_and_check<std::optional<double>>("+4.2\r\n"sv, 4.2);

   // bools
   parse_and_check<std::optional<bool>>("#t\r\n"sv, true);
   parse_and_check<std::optional<bool>>("#f\r\n"sv, false);
   parse_and_check<std::optional<bool>>("+t\r\n"sv, true);

   // strings
   parse_and_check<std::optional<std::string>>("+abc\r\n"sv, "abc"s);
   parse_and_check<std::optional<std::string>>("$3\r\nabc\r\n"sv, "abc"s);
   parse_and_check<std::optional<std::string>>(":42\r\n"sv, "42"s);

   // An empty string is not a NULL
   parse_and_check<std::optional<std::string>>("$0\r\n\r\n"sv, ""s);

   // array-like
   parse_and_check<std::optional<std::vector<int>>>("*2\r\n:1\r\n:2\r\n"sv, std::vector<int>{1, 2});
   parse_and_check<std::optional<std::vector<int>>>(
      "*2\r\n+1\r\n$1\r\n2\r\n"sv,
      std::vector<int>{1, 2});
   parse_and_check<std::optional<std::list<std::string>>>(
      "*2\r\n+ab\r\n+cd\r\n"sv,
      std::list<std::string>{"ab", "cd"});
   parse_and_check<std::optional<std::array<int, 2>>>(
      "*2\r\n:1\r\n:2\r\n"sv,
      std::array<int, 2>{1, 2});

   // sets
   parse_and_check<std::optional<std::set<std::string>>>(
      "~2\r\n+ab\r\n+cd\r\n"sv,
      std::set<std::string>{"ab", "cd"});

   // maps
   parse_and_check<std::optional<std::map<std::string, int>>>(
      "%2\r\n+ab\r\n:1\r\n+cd\r\n:2\r\n"sv,
      std::map<std::string, int>{
         {"ab", 1},
         {"cd", 2}
   });

   // Element types: optionals (https://github.com/boostorg/redis/issues/233) and custom types
   parse_and_check<std::optional<std::vector<std::optional<int>>>>(
      "*2\r\n:1\r\n_\r\n"sv,
      std::vector<std::optional<int>>{1, std::nullopt});
   parse_and_check<std::optional<std::vector<custom_value>>>(
      "*2\r\n+magic\r\n+other\r\n"sv,
      std::vector<custom_value>{
         custom_value{resp3::type::simple_string, "magic"},
         custom_value{resp3::type::simple_string, "other"}
   });

   // An empty container is not a NULL
   parse_and_check<std::optional<std::vector<int>>>("*0\r\n"sv, std::vector<int>{});
   parse_and_check<std::optional<std::set<std::string>>>("~0\r\n"sv, std::set<std::string>{});
   parse_and_check<std::optional<std::map<std::string, int>>>(
      "%0\r\n"sv,
      std::map<std::string, int>{});

   // custom types
   parse_and_check<std::optional<custom_value>>(
      "+magic\r\n"sv,
      custom_value{resp3::type::simple_string, "magic"});
   parse_and_check<std::optional<custom_value>>(
      "+other\r\n"sv,
      custom_value{resp3::type::simple_string, "other"});
   parse_and_check<std::optional<custom_value>>("_\r\n"sv, std::nullopt);
}

// A RESP3 NULL yields an empty optional
void test_null()
{
   // Scalars
   parse_and_check<std::optional<int>>("_\r\n"sv, std::nullopt);
   parse_and_check<std::optional<double>>("_\r\n"sv, std::nullopt);
   parse_and_check<std::optional<bool>>("_\r\n"sv, std::nullopt);
   parse_and_check<std::optional<std::string>>("_\r\n"sv, std::nullopt);

   // Containers
   parse_and_check<std::optional<std::vector<int>>>("_\r\n"sv, std::nullopt);
   parse_and_check<std::optional<std::list<std::string>>>("_\r\n"sv, std::nullopt);
   parse_and_check<std::optional<std::array<int, 2>>>("_\r\n"sv, std::nullopt);
   parse_and_check<std::optional<std::set<std::string>>>("_\r\n"sv, std::nullopt);
   parse_and_check<std::optional<std::map<std::string, int>>>("_\r\n"sv, std::nullopt);

   // Custom type
   parse_and_check<std::optional<custom_value>>("_\r\n"sv, std::nullopt);
}

// Conversion errors are propagated
void test_error()
{
   // Scalars
   check_parse_error<std::optional<int>>("+abc\r\n"sv, error::not_a_number);
   check_parse_error<std::optional<double>>("+abc\r\n"sv, error::not_a_double);
   check_parse_error<std::optional<int>>("*1\r\n:1\r\n"sv, error::expects_resp3_simple_type);
   check_parse_error<std::optional<std::string>>(
      "%1\r\n+a\r\n+b\r\n"sv,
      error::expects_resp3_simple_type);

   // Containers
   check_parse_error<std::optional<std::list<std::string>>>(
      "+ab\r\n"sv,
      error::expects_resp3_aggregate);
   check_parse_error<std::optional<std::set<std::string>>>(
      "*1\r\n+ab\r\n"sv,
      error::expects_resp3_set);
   check_parse_error<std::optional<std::map<std::string, int>>>(
      "+ab\r\n"sv,
      error::expects_resp3_map);
   check_parse_error<std::optional<std::vector<int>>>(
      "*2\r\n:1\r\n+abc\r\n"sv,
      error::not_a_number);
   check_parse_error<std::optional<std::vector<int>>>("*2\r\n:1\r\n_\r\n"sv, error::resp3_null);
   check_parse_error<std::optional<std::array<int, 2>>>("*1\r\n:1\r\n"sv, error::incompatible_size);
}

}  // namespace

int main()
{
   test_success();
   test_null();
   test_error();

   return boost::report_errors();
}
