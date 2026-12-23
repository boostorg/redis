/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#include <boost/redis/adapter/adapt.hpp>
#include <boost/redis/error.hpp>
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/response.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/system/error_code.hpp>

#include "std_operators.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace boost::redis;
using namespace std::literals;
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::system::error_code;

// Maps and attributes can be received in the following data types:
// (K and V are scalars: ints, double, bool, optional<T>...)
//   - std::map<K, V>
//   - std::multimap<K, V>
//   - std::unordered_map<K, V>
//   - std::unordered_multimap<K, V>
//   - std::vector<std::pair<K, V>>
//   - std::vector<V>

namespace {

// A user-defined type, to check that adapters use the boost_redis_from_bulk customization point
struct custom_value {
   bool is_magic{false};

   friend bool operator==(custom_value lhs, custom_value rhs) noexcept
   {
      return lhs.is_magic == rhs.is_magic;
   }
   friend bool operator<(custom_value lhs, custom_value rhs) noexcept
   {
      return lhs.is_magic < rhs.is_magic;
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

}  // namespace

namespace std {

template <>
struct hash<custom_value> {
   std::size_t operator()(custom_value v) const noexcept { return std::hash<bool>{}(v.is_magic); }
};

}  // namespace std

namespace {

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

void test_map()
{
   do_test_success(
      "%1\r\n:123\r\n:456\r\n"sv,
      std::map<int, int>{
         {123, 456}
   });

   do_test_success(
      "%1\r\n+123\r\n+456\r\n"sv,
      std::map<int, int>{
         {123, 456}
   });  // int conversions work

   do_test_success(
      "%1\r\n:123\r\n+abc\r\n"sv,
      std::map<int, std::string>{
         {123, "abc"}
   });

   do_test_success(
      "%1\r\n+abc\r\n:123\r\n"sv,
      std::map<std::string, int>{
         {"abc", 123}
   });

   do_test_success(
      "%1\r\n:abc\r\n:def\r\n"sv,
      std::map<std::string, std::string>{
         {"abc", "def"}
   });

   // Optionals
   do_test_success(
      "%1\r\n:123\r\n:456\r\n"sv,
      std::map<int, std::optional<int>>{
         {123, {456}}
   });

   do_test_success(
      "%1\r\n:123\r\n_\r\n"sv,
      std::map<int, std::optional<int>>{
         {123, std::nullopt}
   });

   // Empty values
   do_test_success("%0\r\n"sv, std::map<std::string, std::string>{});

   // Duplicate key
   do_test_success(
      "%2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv,
      std::map<std::string, std::string>{
         {"ab", "ef"}
   });
}

void test_unordered_map()
{
   // Scalars
   do_test_success(
      "%1\r\n:123\r\n:456\r\n"sv,
      std::unordered_map<int, int>{
         {123, 456}
   });

   do_test_success(
      "%1\r\n+abc\r\n:123\r\n"sv,
      std::unordered_map<std::string, std::string>{
         {"abc", "123"}
   });

   // Optionals
   do_test_success(
      "%1\r\n:123\r\n:456\r\n"sv,
      std::unordered_map<int, std::optional<int>>{
         {123, {456}}
   });

   do_test_success(
      "%1\r\n:123\r\n_\r\n"sv,
      std::unordered_map<int, std::optional<int>>{
         {123, std::nullopt}
   });

   // Empty values
   do_test_success("%0\r\n"sv, std::unordered_map<std::string, std::string>{});

   // Duplicate key
   do_test_success(
      "%2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv,
      std::unordered_map<std::string, std::string>{
         {"ab", "ef"}
   });
}

void test_multimap()
{
   // Scalars
   do_test_success(
      "%1\r\n:123\r\n:456\r\n"sv,
      std::multimap<int, int>{
         {123, 456}
   });

   do_test_success(
      "%1\r\n+abc\r\n:123\r\n"sv,
      std::multimap<std::string, std::string>{
         {"abc", "123"}
   });

   // Optionals
   do_test_success(
      "%1\r\n:123\r\n:456\r\n"sv,
      std::multimap<int, std::optional<int>>{
         {123, {456}}
   });

   do_test_success(
      "%1\r\n:123\r\n_\r\n"sv,
      std::multimap<int, std::optional<int>>{
         {123, std::nullopt}
   });

   // Empty values
   do_test_success("%0\r\n"sv, std::multimap<std::string, std::string>{});

   // Several key/value pairs
   do_test_success(
      "%2\r\n+ab\r\n+cd\r\n+ef\r\n+gh\r\n"sv,
      std::multimap<std::string, std::string>{
         {"ab", "cd"},
         {"ef", "gh"}
   });

   // Duplicate keys are kept, in insertion order
   do_test_success(
      "%2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv,
      std::multimap<std::string, std::string>{
         {"ab", "cd"},
         {"ab", "ef"}
   });
}

void test_unordered_multimap()
{
   // Scalars
   do_test_success(
      "%1\r\n:123\r\n:456\r\n"sv,
      std::unordered_multimap<int, int>{
         {123, 456}
   });

   do_test_success(
      "%1\r\n+abc\r\n:123\r\n"sv,
      std::unordered_multimap<std::string, std::string>{
         {"abc", "123"}
   });

   // Optionals
   do_test_success(
      "%1\r\n:123\r\n:456\r\n"sv,
      std::unordered_multimap<int, std::optional<int>>{
         {123, {456}}
   });

   do_test_success(
      "%1\r\n:123\r\n_\r\n"sv,
      std::unordered_multimap<int, std::optional<int>>{
         {123, std::nullopt}
   });

   // Empty values
   do_test_success("%0\r\n"sv, std::unordered_multimap<std::string, std::string>{});

   // Several key/value pairs
   do_test_success(
      "%2\r\n+ab\r\n+cd\r\n+ef\r\n+gh\r\n"sv,
      std::unordered_multimap<std::string, std::string>{
         {"ab", "cd"},
         {"ef", "gh"}
   });

   // Duplicate keys are kept
   do_test_success(
      "%2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv,
      std::unordered_multimap<std::string, std::string>{
         {"ab", "cd"},
         {"ab", "ef"}
   });
}

void test_vector_pair()
{
   // Scalars
   do_test_success(
      "%1\r\n:123\r\n:456\r\n"sv,
      std::vector<std::pair<int, int>>{
         {123, 456}
   });

   do_test_success(
      "%1\r\n+abc\r\n:123\r\n"sv,
      std::vector<std::pair<std::string, std::string>>{
         {"abc", "123"}
   });

   // Optionals
   do_test_success(
      "%1\r\n:123\r\n:456\r\n"sv,
      std::vector<std::pair<int, std::optional<int>>>{
         {123, {456}}
   });

   do_test_success(
      "%1\r\n:123\r\n_\r\n"sv,
      std::vector<std::pair<int, std::optional<int>>>{
         {123, std::nullopt}
   });

   // Empty values
   do_test_success("%0\r\n"sv, std::vector<std::pair<std::string, std::string>>{});

   // Several key/value pairs, in the order they were received
   do_test_success(
      "%2\r\n+ef\r\n+gh\r\n+ab\r\n+cd\r\n"sv,
      std::vector<std::pair<std::string, std::string>>{
         {"ef", "gh"},
         {"ab", "cd"}
   });

   // Duplicate keys are kept
   do_test_success(
      "%2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv,
      std::vector<std::pair<std::string, std::string>>{
         {"ab", "cd"},
         {"ab", "ef"}
   });
}

void test_vector()
{
   // Regular value
   do_test_success("%1\r\n+123\r\n+456\r\n"sv, std::vector<std::string>{"123", "456"});

   // Other scalar types
   do_test_success("%1\r\n+123\r\n+456\r\n"sv, std::vector<int>{123, 456});

   // Optionals
   do_test_success("%1\r\n+123\r\n_\r\n"sv, std::vector<std::optional<int>>{123, std::nullopt});

   // Empty values
   do_test_success("%0\r\n"sv, std::vector<std::string>{});

   // Several key/value pairs
   do_test_success(
      "%2\r\n+123\r\n+456\r\n+abc\r\n+def\r\n"sv,
      std::vector<std::string>{"123", "456", "abc", "def"});

   // Duplicate keys
   do_test_success(
      "%2\r\n+123\r\n+456\r\n+123\r\n+def\r\n"sv,
      std::vector<std::string>{"123", "456", "123", "def"});
}

// Types implementing boost_redis_from_bulk can be used as keys and values
template <class K, class V>
using vector_of_pairs = std::vector<std::pair<K, V>>;

template <template <class...> class Map>
void test_custom_value_map()
{
   // As key
   do_test_success(
      "%2\r\n+magic\r\n:1\r\n+other\r\n:2\r\n"sv,
      Map<custom_value, int>{
         {custom_value{true},  1},
         {custom_value{false}, 2}
   });

   // As value
   do_test_success(
      "%2\r\n:1\r\n+magic\r\n:2\r\n+other\r\n"sv,
      Map<int, custom_value>{
         {1, custom_value{true} },
         {2, custom_value{false}}
   });

   // As key and value
   do_test_success(
      "%1\r\n+magic\r\n+other\r\n"sv,
      Map<custom_value, custom_value>{
         {custom_value{true}, custom_value{false}}
   });

   // TODO: optional here should work
   // // Optional, as key
   // do_test_success(
   //    "%2\r\n+magic\r\n:1\r\n_\r\n:2\r\n"sv,
   //    Map<std::optional<custom_value>, int>{
   //       {custom_value{true}, 1},
   //       {std::nullopt,       2}
   // });

   // // Optional, as value
   // do_test_success(
   //    "%2\r\n:1\r\n+magic\r\n:2\r\n_\r\n"sv,
   //    Map<int, std::optional<custom_value>>{
   //       {1, custom_value{true}},
   //       {2, std::nullopt      }
   // });
}

void test_custom_value()
{
   test_custom_value_map<std::map>();
   test_custom_value_map<std::unordered_map>();
   test_custom_value_map<std::multimap>();
   test_custom_value_map<std::unordered_multimap>();
   test_custom_value_map<vector_of_pairs>();

   // vector
   do_test_success(
      "%1\r\n+magic\r\n+other\r\n"sv,
      std::vector<custom_value>{custom_value{true}, custom_value{false}});
   do_test_success(
      "%1\r\n+magic\r\n_\r\n"sv,
      std::vector<std::optional<custom_value>>{custom_value{true}, std::nullopt});
}

// Custom allocator/comparison functions/hash
// Attribute type
// Empty values

// void do_test_error(
//    std::string_view input,
//    error_code expected,
//    boost::source_location loc = BOOST_CURRENT_LOCATION)
// {
//    response<double> value;
//    if (!BOOST_TEST_EQ(do_parse(input, value), expected))
//       std::cerr << "  Called from " << loc << std::endl;
// }

// Error tests:
//   key parsing fails (e.g. unrelated type)
//   value parsing fails (e.g. unrelated type)
//   unrelated type: fill this

// // Unrelated RESP3 types cause errors
// void test_unrelated_resp3_types()
// {
//    // array
//    do_test_error("*1\r\n,4.2\r\n"sv, error::expects_resp3_simple_type);

//    // push
//    do_test_error(">1\r\n,4.2\r\n"sv, error::expects_resp3_simple_type);

//    // set
//    do_test_error("~1\r\n,4.2\r\n"sv, error::expects_resp3_simple_type);

//    // map
//    do_test_error("%1\r\n,4.2\r\n,4.3\r\n"sv, error::expects_resp3_simple_type);

//    // attribute
//    do_test_error("|1\r\n,4.2\r\n,4.3\r\n"sv, error::expects_resp3_simple_type);

//    // number
//    // TODO: this should likely fail. We should look at the type in the node.
//    // do_test_error(":42\r\n"sv, error::not_a_double);

//    // big number
//    // TODO: this should likely fail. We should look at the type in the node.
//    // do_test_error("(1234\r\n"sv, error::not_a_double);

//    // boolean
//    do_test_error("#t\r\n"sv, error::not_a_double);
//    do_test_error("#f\r\n"sv, error::not_a_double);

//    // verbatim string
//    do_test_error("=7\r\ntxt:4.2\r\n"sv, error::not_a_double);
// }

}  // namespace

int main()
{
   test_map();
   test_unordered_map();
   test_multimap();
   test_unordered_multimap();
   test_vector_pair();
   test_vector();
   test_custom_value();

   return boost::report_errors();
}
