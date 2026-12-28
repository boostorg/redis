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
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::system::error_code;

// Arrays (and other aggregates) can be received in the following data types:
// (T is a scalar: ints, double, bool, string, optional<T>...)
//   - std::vector<T>
//   - std::list<T>
//   - std::deque<T>
//   - std::array<T, N>

namespace {

// A user-defined type, to check that adapters use the boost_redis_from_bulk customization point
struct custom_value {
   bool is_magic{false};

   friend bool operator==(custom_value lhs, custom_value rhs) noexcept
   {
      return lhs.is_magic == rhs.is_magic;
   }
   friend std::ostream& operator<<(std::ostream& os, custom_value v)
   {
      return os << "custom_value{" << v.is_magic << "}";
   }
};

void boost_redis_from_bulk(custom_value& to, resp3::node_view const& node, error_code&)
{
   to.is_magic = node.value == "magic";
}

// Containers with custom allocators are supported
template <class T>
struct custom_allocator : std::allocator<T> {
   custom_allocator() = default;
   template <class U>
   custom_allocator(custom_allocator<U> const&) noexcept
   { }

   friend bool operator==(custom_allocator, custom_allocator) noexcept { return true; }
   friend bool operator!=(custom_allocator, custom_allocator) noexcept { return false; }
};

// TODO: duplicated
template <class T>
error_code do_parse(std::string_view from, T& into)
{
   parser p;
   error_code ec;
   auto adapter = boost_redis_adapt(into);
   bool done = parse(p, from, adapter, ec);
   if (!done)
      return std::make_error_code(std::errc::bad_message);
   if (ec)
      return ec;
   return {};
}

template <class T>
void do_test_success(
   std::string_view input,
   T expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<T> value;
   bool ok = true;
   ok &= BOOST_TEST_EQ(do_parse(input, value), error_code());
   ok &= BOOST_TEST_EQ(value, response<T>{std::move(expected)});
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

// Behavior common to all dynamically-sized containers
template <template <class...> class Container>
void test_containers()
{
   // Scalars. The usual conversions for the element types apply
   do_test_success("*2\r\n+ab\r\n$2\r\ncd\r\n"sv, Container<std::string>{"ab", "cd"});
   do_test_success("*2\r\n:1\r\n:2\r\n"sv, Container<int>{1, 2});
   do_test_success("*2\r\n+1\r\n$1\r\n2\r\n"sv, Container<int>{1, 2});
   do_test_success("*2\r\n:1\r\n:2\r\n"sv, Container<std::string>{"1", "2"});
   do_test_success("*2\r\n,1.5\r\n+2.5\r\n"sv, Container<double>{1.5, 2.5});

   // Optionals (https://github.com/boostorg/redis/issues/233)
   do_test_success("*3\r\n:1\r\n_\r\n:3\r\n"sv, Container<std::optional<int>>{1, std::nullopt, 3});
   do_test_success(
      "*2\r\n_\r\n+ab\r\n"sv,
      Container<std::optional<std::string>>{std::nullopt, "ab"});

   // Custom type (boost_redis_from_bulk)
   do_test_success(
      "*2\r\n+magic\r\n+other\r\n"sv,
      Container<custom_value>{custom_value{true}, custom_value{false}});

   // TODO: optional here should work
   // do_test_success(
   //    "*2\r\n+magic\r\n_\r\n"sv,
   //    Container<std::optional<custom_value>>{custom_value{true}, std::nullopt});

   // Empty values
   do_test_success("*0\r\n"sv, Container<std::string>{});
   do_test_success("*0\r\n"sv, Container<int>{});

   // Duplicates are kept, in the order they were received
   do_test_success("*3\r\n+ab\r\n+ab\r\n+cd\r\n"sv, Container<std::string>{"ab", "ab", "cd"});

   // Custom allocators
   do_test_success("*2\r\n:1\r\n:2\r\n"sv, Container<int, custom_allocator<int>>{1, 2});
   do_test_success(
      "*2\r\n+ab\r\n+cd\r\n"sv,
      Container<std::string, custom_allocator<std::string>>{"ab", "cd"});

   // Other aggregate RESP3 types are compatible.
   // Maps and attributes are flattened (key, value, key, value...)
   do_test_success("~2\r\n+ab\r\n+cd\r\n"sv, Container<std::string>{"ab", "cd"});  // set
   do_test_success(">2\r\n+ab\r\n+cd\r\n"sv, Container<std::string>{"ab", "cd"});  // push
   do_test_success(
      "%2\r\n+ab\r\n+cd\r\n+ef\r\n+gh\r\n"sv,
      Container<std::string>{"ab", "cd", "ef", "gh"});  // map
   do_test_success(
      "|2\r\n+ab\r\n+cd\r\n+ef\r\n+gh\r\n"sv,
      Container<std::string>{"ab", "cd", "ef", "gh"});  // attribute
}

// Booleans. Not part of test_containers because of std::vector<bool>
void test_bool()
{
   constexpr auto input = "*2\r\n#t\r\n#f\r\n"sv;

   do_test_success(input, std::list<bool>{true, false});
   do_test_success(input, std::deque<bool>{true, false});

   // TODO: std::vector<bool> should work. It doesn't compile today because
   // vector_impl passes result.back() (a proxy object) to boost_redis_from_bulk
   // do_test_success(input, std::vector<bool>{true, false});
}

// std::array behaves like the other containers, but its size must match the input
void test_array()
{
   // Scalars. The usual conversions for the element types apply
   do_test_success("*2\r\n+ab\r\n$2\r\ncd\r\n"sv, std::array<std::string, 2>{"ab", "cd"});
   do_test_success("*2\r\n:1\r\n:2\r\n"sv, std::array<int, 2>{1, 2});
   do_test_success("*2\r\n+1\r\n$1\r\n2\r\n"sv, std::array<int, 2>{1, 2});
   do_test_success("*2\r\n:1\r\n:2\r\n"sv, std::array<std::string, 2>{"1", "2"});
   do_test_success("*2\r\n,1.5\r\n+2.5\r\n"sv, std::array<double, 2>{1.5, 2.5});
   do_test_success("*2\r\n#t\r\n#f\r\n"sv, std::array<bool, 2>{true, false});

   // Optionals
   do_test_success(
      "*3\r\n:1\r\n_\r\n:3\r\n"sv,
      std::array<std::optional<int>, 3>{1, std::nullopt, 3});
   do_test_success(
      "*2\r\n_\r\n+ab\r\n"sv,
      std::array<std::optional<std::string>, 2>{std::nullopt, "ab"});

   // Custom type (boost_redis_from_bulk)
   do_test_success(
      "*2\r\n+magic\r\n+other\r\n"sv,
      std::array<custom_value, 2>{custom_value{true}, custom_value{false}});

   // TODO: optional here should work
   // do_test_success(
   //    "*2\r\n+magic\r\n_\r\n"sv,
   //    std::array<std::optional<custom_value>, 2>{custom_value{true}, std::nullopt});

   // Empty values
   do_test_success("*0\r\n"sv, std::array<std::string, 0>{});

   // Duplicates
   do_test_success("*3\r\n+ab\r\n+ab\r\n+cd\r\n"sv, std::array<std::string, 3>{"ab", "ab", "cd"});

   // Other aggregate RESP3 types are compatible.
   // Maps and attributes are flattened (key, value, key, value...)
   do_test_success("~2\r\n+ab\r\n+cd\r\n"sv, std::array<std::string, 2>{"ab", "cd"});  // set
   do_test_success(">2\r\n+ab\r\n+cd\r\n"sv, std::array<std::string, 2>{"ab", "cd"});  // push
   do_test_success(
      "%2\r\n+ab\r\n+cd\r\n+ef\r\n+gh\r\n"sv,
      std::array<std::string, 4>{"ab", "cd", "ef", "gh"});  // map
   do_test_success(
      "|2\r\n+ab\r\n+cd\r\n+ef\r\n+gh\r\n"sv,
      std::array<std::string, 4>{"ab", "cd", "ef", "gh"});  // attribute
}

template <class T>
void do_test_error(
   std::string_view input,
   error_code expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<T> value;
   if (!BOOST_TEST_EQ(do_parse(input, value), expected))
      std::cerr << "  Called from " << loc << std::endl;
}

// If the input is not an aggregate, an error is issued.
// Use strings as values because they accept all types.
template <class T>
void test_not_an_aggregate()
{
   do_test_error<T>("+ab\r\n"sv, error::expects_resp3_aggregate);            // simple_string
   do_test_error<T>(":42\r\n"sv, error::expects_resp3_aggregate);            // number
   do_test_error<T>(",4.2\r\n"sv, error::expects_resp3_aggregate);           // doublean
   do_test_error<T>("#t\r\n"sv, error::expects_resp3_aggregate);             // boolean
   do_test_error<T>("(1234\r\n"sv, error::expects_resp3_aggregate);          // big_number
   do_test_error<T>("=7\r\ntxt:abc\r\n"sv, error::expects_resp3_aggregate);  // verbatim_string
   do_test_error<T>("$2\r\nab\r\n"sv, error::expects_resp3_aggregate);       // blob_string
   do_test_error<T>(";2\r\nab\r\n"sv, error::expects_resp3_aggregate);       // streamed_string_part
}

// Streamed strings are not aggregates, either
void test_streamed_string_not_an_aggregate()
{
   constexpr auto input = "$?\r\n;2\r\nab\r\n;0\r\n"sv;

   do_test_error<std::array<std::string, 1>>(input, error::expects_resp3_aggregate);

   // TODO: streamed strings are accepted as if they were an aggregate:
   // the streamed_string node has depth 1 and is not an aggregate, so the depth check doesn't catch it
   // do_test_error<std::list<std::string>>(input, error::expects_resp3_aggregate);
   // do_test_error<std::deque<std::string>>(input, error::expects_resp3_aggregate);
   // do_test_error<std::vector<std::string>>(input, error::expects_resp3_aggregate);
}

// If an element fails parsing, the error is propagated
template <class T>
void test_values_error()
{
   do_test_error<T>("*2\r\n:1\r\n+abc\r\n"sv, error::not_a_number);
   do_test_error<T>("*2\r\n:1\r\n#t\r\n"sv, error::not_a_number);
   do_test_error<T>("*2\r\n:1\r\n_\r\n"sv, error::resp3_null);
}

// std::array: the input size must match the array size
void test_array_size()
{
   do_test_error<std::array<int, 2>>("*3\r\n:1\r\n:2\r\n:3\r\n"sv, error::incompatible_size);
   do_test_error<std::array<int, 2>>("%2\r\n:1\r\n:2\r\n:3\r\n:4\r\n"sv, error::incompatible_size);
   do_test_error<std::array<int, 2>>("*1\r\n:1\r\n"sv, error::incompatible_size);
   do_test_error<std::array<int, 2>>("*0\r\n"sv, error::incompatible_size);
}

// Nested aggregates are not supported
void test_nested_aggregate()
{
   // std::array issues an error
   do_test_error<std::array<std::string, 1>>(
      "*1\r\n*1\r\n$2\r\nab\r\n"sv,
      error::nested_aggregate_not_supported);
   do_test_error<std::array<int, 2>>(
      "*2\r\n:1\r\n*1\r\n:2\r\n"sv,
      error::nested_aggregate_not_supported);
   do_test_error<std::array<int, 2>>(
      "*2\r\n:1\r\n%1\r\n:2\r\n:3\r\n"sv,
      error::nested_aggregate_not_supported);

   // TODO: dynamically-sized containers accept nested aggregates, flattening them
   // (e.g. this yields {1, 2}). They should probably fail, like std::array does.
   // do_test_error<std::vector<int>>("*2\r\n:1\r\n*1\r\n:2\r\n"sv, error::nested_aggregate_not_supported);
   // do_test_error<std::list<int>>("*2\r\n:1\r\n*1\r\n:2\r\n"sv, error::nested_aggregate_not_supported);
   // do_test_error<std::deque<int>>("*2\r\n:1\r\n*1\r\n:2\r\n"sv, error::nested_aggregate_not_supported);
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
