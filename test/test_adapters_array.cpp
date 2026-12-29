//
// Copyright (c) 2026 Marcelo Zimbres Silva (mzimbres@gmail.com),
// Ruben Perez Hidalgo (rubenperez038 at gmail dot com)
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

#include <boost/config.hpp>

// TODO: MSVC reports unreachable code in array_impl::on_node for std::array<T, 0>,
// because at() always throws. This must be placed before including the adapters,
// since the warning is issued during code generation.
#ifdef BOOST_MSVC
#pragma warning(disable : 4702)
#endif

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
#include <deque>
#include <iostream>
#include <list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

using namespace boost::redis;
using namespace std::literals;
using boost::system::error_code;
using boost::redis::test::custom_allocator;
using boost::redis::test::custom_value;
using boost::redis::test::check_parse_error;
using boost::redis::test::parse_and_check;

// Arrays (and other aggregates) can be received in the following data types:
// (T is a scalar: ints, double, bool, string, optional<T>...)
//   - std::vector<T>
//   - std::list<T>
//   - std::deque<T>
//   - std::array<T, N>

namespace {

// Behavior common to all dynamically-sized containers
template <template <class...> class Container>
void test_containers()
{
   // Scalars. The usual conversions for the element types apply
   parse_and_check("*2\r\n+ab\r\n$2\r\ncd\r\n"sv, Container<std::string>{"ab", "cd"});
   parse_and_check("*2\r\n:1\r\n:2\r\n"sv, Container<int>{1, 2});
   parse_and_check("*2\r\n+1\r\n$1\r\n2\r\n"sv, Container<int>{1, 2});
   parse_and_check("*2\r\n:1\r\n:2\r\n"sv, Container<std::string>{"1", "2"});
   parse_and_check("*2\r\n,1.5\r\n+2.5\r\n"sv, Container<double>{1.5, 2.5});

   // Optionals (https://github.com/boostorg/redis/issues/233)
   parse_and_check("*3\r\n:1\r\n_\r\n:3\r\n"sv, Container<std::optional<int>>{1, std::nullopt, 3});
   parse_and_check(
      "*2\r\n_\r\n+ab\r\n"sv,
      Container<std::optional<std::string>>{std::nullopt, "ab"});

   // Custom type (boost_redis_from_bulk)
   parse_and_check(
      "*2\r\n+magic\r\n+other\r\n"sv,
      Container<custom_value>{
         custom_value{resp3::type::simple_string, "magic"},
         custom_value{resp3::type::simple_string, "other"}
   });

   // TODO: optional here should work
   // parse_and_check(
   //    "*2\r\n+magic\r\n_\r\n"sv,
   //    Container<std::optional<custom_value>>{
   //       custom_value{resp3::type::simple_string, "magic"},
   //       std::nullopt});

   // Empty values
   parse_and_check("*0\r\n"sv, Container<std::string>{});
   parse_and_check("*0\r\n"sv, Container<int>{});

   // Duplicates are kept, in the order they were received
   parse_and_check("*3\r\n+ab\r\n+ab\r\n+cd\r\n"sv, Container<std::string>{"ab", "ab", "cd"});

   // Custom allocators
   parse_and_check("*2\r\n:1\r\n:2\r\n"sv, Container<int, custom_allocator<int>>{1, 2});
   parse_and_check(
      "*2\r\n+ab\r\n+cd\r\n"sv,
      Container<std::string, custom_allocator<std::string>>{"ab", "cd"});

   // Other aggregate RESP3 types are compatible.
   // Maps and attributes are flattened (key, value, key, value...)
   parse_and_check("~2\r\n+ab\r\n+cd\r\n"sv, Container<std::string>{"ab", "cd"});  // set
   parse_and_check(">2\r\n+ab\r\n+cd\r\n"sv, Container<std::string>{"ab", "cd"});  // push
   parse_and_check(
      "%2\r\n+ab\r\n+cd\r\n+ef\r\n+gh\r\n"sv,
      Container<std::string>{"ab", "cd", "ef", "gh"});  // map
   parse_and_check(
      "|2\r\n+ab\r\n+cd\r\n+ef\r\n+gh\r\n"sv,
      Container<std::string>{"ab", "cd", "ef", "gh"});  // attribute
}

// Booleans. Not part of test_containers because of std::vector<bool>
void test_bool()
{
   constexpr auto input = "*2\r\n#t\r\n#f\r\n"sv;

   parse_and_check(input, std::list<bool>{true, false});
   parse_and_check(input, std::deque<bool>{true, false});

   // TODO: std::vector<bool> should work. It doesn't compile today because
   // vector_impl passes result.back() (a proxy object) to boost_redis_from_bulk
   // parse_and_check(input, std::vector<bool>{true, false});
}

// std::array behaves like the other containers, but its size must match the input
void test_array()
{
   // Scalars. The usual conversions for the element types apply
   parse_and_check("*2\r\n+ab\r\n$2\r\ncd\r\n"sv, std::array<std::string, 2>{"ab", "cd"});
   parse_and_check("*2\r\n:1\r\n:2\r\n"sv, std::array<int, 2>{1, 2});
   parse_and_check("*2\r\n+1\r\n$1\r\n2\r\n"sv, std::array<int, 2>{1, 2});
   parse_and_check("*2\r\n:1\r\n:2\r\n"sv, std::array<std::string, 2>{"1", "2"});
   parse_and_check("*2\r\n,1.5\r\n+2.5\r\n"sv, std::array<double, 2>{1.5, 2.5});
   parse_and_check("*2\r\n#t\r\n#f\r\n"sv, std::array<bool, 2>{true, false});

   // Optionals
   parse_and_check(
      "*3\r\n:1\r\n_\r\n:3\r\n"sv,
      std::array<std::optional<int>, 3>{1, std::nullopt, 3});
   parse_and_check(
      "*2\r\n_\r\n+ab\r\n"sv,
      std::array<std::optional<std::string>, 2>{std::nullopt, "ab"});

   // Custom type (boost_redis_from_bulk)
   parse_and_check(
      "*2\r\n+magic\r\n+other\r\n"sv,
      std::array<custom_value, 2>{
         custom_value{resp3::type::simple_string, "magic"},
         custom_value{resp3::type::simple_string, "other"}
   });

   // TODO: optional here should work
   // parse_and_check(
   //    "*2\r\n+magic\r\n_\r\n"sv,
   //    std::array<std::optional<custom_value>, 2>{
   //       custom_value{resp3::type::simple_string, "magic"},
   //       std::nullopt});

   // Empty values
   parse_and_check("*0\r\n"sv, std::array<std::string, 0>{});

   // Duplicates
   parse_and_check("*3\r\n+ab\r\n+ab\r\n+cd\r\n"sv, std::array<std::string, 3>{"ab", "ab", "cd"});

   // Other aggregate RESP3 types are compatible.
   // Maps and attributes are flattened (key, value, key, value...)
   parse_and_check("~2\r\n+ab\r\n+cd\r\n"sv, std::array<std::string, 2>{"ab", "cd"});  // set
   parse_and_check(">2\r\n+ab\r\n+cd\r\n"sv, std::array<std::string, 2>{"ab", "cd"});  // push
   parse_and_check(
      "%2\r\n+ab\r\n+cd\r\n+ef\r\n+gh\r\n"sv,
      std::array<std::string, 4>{"ab", "cd", "ef", "gh"});  // map
   parse_and_check(
      "|2\r\n+ab\r\n+cd\r\n+ef\r\n+gh\r\n"sv,
      std::array<std::string, 4>{"ab", "cd", "ef", "gh"});  // attribute
}

// If the input is not an aggregate, an error is issued.
// Use strings as values because they accept all types.
template <class T>
void test_not_an_aggregate()
{
   check_parse_error<T>("+ab\r\n"sv, error::expects_resp3_aggregate);            // simple_string
   check_parse_error<T>(":42\r\n"sv, error::expects_resp3_aggregate);            // number
   check_parse_error<T>(",4.2\r\n"sv, error::expects_resp3_aggregate);           // doublean
   check_parse_error<T>("#t\r\n"sv, error::expects_resp3_aggregate);             // boolean
   check_parse_error<T>("(1234\r\n"sv, error::expects_resp3_aggregate);          // big_number
   check_parse_error<T>("=7\r\ntxt:abc\r\n"sv, error::expects_resp3_aggregate);  // verbatim_string
   check_parse_error<T>("$2\r\nab\r\n"sv, error::expects_resp3_aggregate);       // blob_string
   check_parse_error<T>(";2\r\nab\r\n"sv, error::expects_resp3_aggregate);  // streamed_string_part
}

// Streamed strings are not aggregates, either
void test_streamed_string_not_an_aggregate()
{
   constexpr auto input = "$?\r\n;2\r\nab\r\n;0\r\n"sv;

   check_parse_error<std::array<std::string, 1>>(input, error::expects_resp3_aggregate);

   // TODO: streamed strings are accepted as if they were an aggregate:
   // the streamed_string node has depth 1 and is not an aggregate, so the depth check doesn't catch it
   // check_parse_error<std::list<std::string>>(input, error::expects_resp3_aggregate);
   // check_parse_error<std::deque<std::string>>(input, error::expects_resp3_aggregate);
   // check_parse_error<std::vector<std::string>>(input, error::expects_resp3_aggregate);
}

// If an element fails parsing, the error is propagated
template <class T>
void test_values_error()
{
   check_parse_error<T>("*2\r\n:1\r\n+abc\r\n"sv, error::not_a_number);
   check_parse_error<T>("*2\r\n:1\r\n#t\r\n"sv, error::not_a_number);
   check_parse_error<T>("*2\r\n:1\r\n_\r\n"sv, error::resp3_null);
}

// std::array: the input size must match the array size
void test_array_size()
{
   check_parse_error<std::array<int, 2>>("*3\r\n:1\r\n:2\r\n:3\r\n"sv, error::incompatible_size);
   check_parse_error<std::array<int, 2>>(
      "%2\r\n:1\r\n:2\r\n:3\r\n:4\r\n"sv,
      error::incompatible_size);
   check_parse_error<std::array<int, 2>>("*1\r\n:1\r\n"sv, error::incompatible_size);
   check_parse_error<std::array<int, 2>>("*0\r\n"sv, error::incompatible_size);
}

// Nested aggregates are not supported
void test_nested_aggregate()
{
   // std::array issues an error
   check_parse_error<std::array<std::string, 1>>(
      "*1\r\n*1\r\n$2\r\nab\r\n"sv,
      error::nested_aggregate_not_supported);
   check_parse_error<std::array<int, 2>>(
      "*2\r\n:1\r\n*1\r\n:2\r\n"sv,
      error::nested_aggregate_not_supported);
   check_parse_error<std::array<int, 2>>(
      "*2\r\n:1\r\n%1\r\n:2\r\n:3\r\n"sv,
      error::nested_aggregate_not_supported);

   // TODO: dynamically-sized containers accept nested aggregates, flattening them
   // (e.g. this yields {1, 2}). They should probably fail, like std::array does.
   // check_parse_error<std::vector<int>>("*2\r\n:1\r\n*1\r\n:2\r\n"sv, error::nested_aggregate_not_supported);
   // check_parse_error<std::list<int>>("*2\r\n:1\r\n*1\r\n:2\r\n"sv, error::nested_aggregate_not_supported);
   // check_parse_error<std::deque<int>>("*2\r\n:1\r\n*1\r\n:2\r\n"sv, error::nested_aggregate_not_supported);
}

}  // namespace

int main()
{
   test_containers<std::vector>();
   test_containers<std::list>();
   test_containers<std::deque>();
   test_bool();
   test_array();

   // TODO: std::vector accepts non-aggregates, storing them as a single element.
   // vector_impl doesn't check the node's depth, like list_impl does.
   // test_not_an_aggregate<std::vector<std::string>>();
   test_not_an_aggregate<std::list<std::string>>();
   test_not_an_aggregate<std::deque<std::string>>();
   test_not_an_aggregate<std::array<std::string, 1>>();
   test_streamed_string_not_an_aggregate();

   test_values_error<std::vector<int>>();
   test_values_error<std::list<int>>();
   test_values_error<std::deque<int>>();
   test_values_error<std::array<int, 2>>();

   test_array_size();
   test_nested_aggregate();

   return boost::report_errors();
}
