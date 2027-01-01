//
// Copyright (c) 2026 Marcelo Zimbres Silva (mzimbres@gmail.com),
// Ruben Perez Hidalgo (rubenperez038 at gmail dot com)
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

#include <boost/redis/adapter/adapt.hpp>
#include <boost/redis/error.hpp>
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/response.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/system/error_code.hpp>

#include "adapter_utils.hpp"
#include "std_operators.hpp"

#include <cmath>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <vector>

using namespace boost::redis;
using namespace std::literals;
using boost::system::error_code;
using boost::redis::test::custom_allocator;
using boost::redis::test::custom_equal;
using boost::redis::test::custom_hash;
using boost::redis::test::custom_value;
using boost::redis::test::do_parse;
using boost::redis::test::check_parse_error;
using boost::redis::test::parse_and_check;

// Maps and attributes can be received in the following data types:
// (K and V are scalars: ints, double, bool, optional<T>...)
//   - std::map<K, V>
//   - std::multimap<K, V>
//   - std::unordered_map<K, V>
//   - std::unordered_multimap<K, V>
//   - std::vector<std::pair<K, V>>
//   - std::vector<V> <= this one is tested in test_adapters_array.cpp

namespace {

// Lets us use std::vector<std::pair<K, V>> like the other map types
template <class K, class V>
using vector_of_pairs = std::vector<std::pair<K, V>>;

// Behavior common to all map-like containers
template <template <class...> class Map>
void test_maps()
{
   // Scalars
   parse_and_check(
      "%1\r\n:123\r\n:456\r\n"sv,
      Map<int, int>{
         {123, 456}
   });

   parse_and_check(
      "%1\r\n+123\r\n+456\r\n"sv,
      Map<int, int>{
         {123, 456}
   });  // int conversions work

   parse_and_check(
      "%1\r\n:123\r\n+abc\r\n"sv,
      Map<int, std::string>{
         {123, "abc"}
   });

   parse_and_check(
      "%1\r\n+abc\r\n:123\r\n"sv,
      Map<std::string, int>{
         {"abc", 123}
   });

   parse_and_check(
      "%1\r\n+abc\r\n:123\r\n"sv,
      Map<std::string, std::string>{
         {"abc", "123"}
   });

   parse_and_check(
      "%1\r\n:abc\r\n:def\r\n"sv,
      Map<std::string, std::string>{
         {"abc", "def"}
   });

   parse_and_check(
      "%2\r\n:1\r\n#t\r\n:2\r\n#f\r\n"sv,
      Map<int, bool>{
         {1, true },
         {2, false}
   });

   parse_and_check(
      "%2\r\n#t\r\n:1\r\n#f\r\n:2\r\n"sv,
      Map<bool, int>{
         {true,  1},
         {false, 2}
   });

   // Optionals
   parse_and_check(
      "%1\r\n:123\r\n:456\r\n"sv,
      Map<int, std::optional<int>>{
         {123, {456}}
   });

   parse_and_check(
      "%1\r\n:123\r\n_\r\n"sv,
      Map<int, std::optional<int>>{
         {123, std::nullopt}
   });

   parse_and_check(
      "%2\r\n:1\r\n:10\r\n_\r\n:20\r\n"sv,
      Map<std::optional<int>, int>{
         {1,            10},
         {std::nullopt, 20}
   });

   parse_and_check(
      "%1\r\n_\r\n_\r\n"sv,
      Map<std::optional<int>, std::optional<int>>{
         {std::nullopt, std::nullopt}
   });

   // Empty values
   parse_and_check("%0\r\n"sv, Map<std::string, std::string>{});

   // Several key/value pairs
   parse_and_check(
      "%2\r\n+ef\r\n+gh\r\n+ab\r\n+cd\r\n"sv,
      Map<std::string, std::string>{
         {"ef", "gh"},
         {"ab", "cd"}
   });

   // Custom type (boost_redis_from_bulk)
   parse_and_check(
      "%2\r\n+magic\r\n:1\r\n+other\r\n:2\r\n"sv,
      Map<custom_value, int>{
         {custom_value{resp3::type::simple_string, "magic"}, 1},
         {custom_value{resp3::type::simple_string, "other"}, 2}
   });

   parse_and_check(
      "%2\r\n:1\r\n+magic\r\n:2\r\n+other\r\n"sv,
      Map<int, custom_value>{
         {1, custom_value{resp3::type::simple_string, "magic"}},
         {2, custom_value{resp3::type::simple_string, "other"}}
   });

   parse_and_check(
      "%1\r\n+magic\r\n+other\r\n"sv,
      Map<custom_value, custom_value>{
         {custom_value{resp3::type::simple_string, "magic"},
          custom_value{resp3::type::simple_string, "other"}}
   });

   // TODO: optional here should work
   // // Optional, as key
   // parse_and_check(
   //    "%2\r\n+magic\r\n:1\r\n_\r\n:2\r\n"sv,
   //    Map<std::optional<custom_value>, int>{
   //       {custom_value{resp3::type::simple_string, "magic"}, 1},
   //       {std::nullopt,       2}
   // });

   // // Optional, as value
   // parse_and_check(
   //    "%2\r\n:1\r\n+magic\r\n:2\r\n_\r\n"sv,
   //    Map<int, std::optional<custom_value>>{
   //       {1, custom_value{resp3::type::simple_string, "magic"}},
   //       {2, std::nullopt      }
   // });
}

// Duplicate keys: the behavior depends on the container
void test_duplicate_keys()
{
   constexpr auto input = "%2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv;

   // Unique-key containers keep the last value
   parse_and_check(
      input,
      std::map<std::string, std::string>{
         {"ab", "ef"}
   });
   parse_and_check(
      input,
      std::unordered_map<std::string, std::string>{
         {"ab", "ef"}
   });

   // Multi-key containers keep all values, in the order they were received
   // TODO: this is not the case today, but it should probably be, fix is trivial.
   parse_and_check(
      input,
      std::multimap<std::string, std::string>{
         {"ab", "ef"},
         {"ab", "cd"},
   });
   parse_and_check(
      input,
      std::unordered_multimap<std::string, std::string>{
         {"ab", "cd"},
         {"ab", "ef"}
   });
   parse_and_check(
      input,
      vector_of_pairs<std::string, std::string>{
         {"ab", "cd"},
         {"ab", "ef"}
   });
   parse_and_check(input, std::vector<std::string>{"ab", "cd", "ab", "ef"});
}

// Parsing several messages into the same object appends the elements
template <template <class...> class Map>
void test_several_messages()
{
   response<Map<std::string, std::string>> value;

   BOOST_TEST_EQ(do_parse("%1\r\n+key1\r\n+value1\r\n"sv, value), error_code());
   BOOST_TEST_EQ(do_parse("%1\r\n+key2\r\n+value2\r\n"sv, value), error_code());
   Map<std::string, std::string> expected{
      {"key1", "value1"},
      {"key2", "value2"}
   };
   BOOST_TEST_EQ(value, (response<Map<std::string, std::string>>{expected}));
}

// The RESP3 attribute type accepts the same container types and is handled like a map
void test_attribute()
{
   // map
   parse_and_check(
      "|1\r\n+ab\r\n+cd\r\n"sv,
      std::map<std::string, std::string>{
         {"ab", "cd"}
   });

   // multimap
   parse_and_check(
      "|2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv,
      std::multimap<std::string, std::string>{
         {"ab", "ef"},
         {"ab", "cd"},
   });

   // vector of pairs
   parse_and_check(
      "|2\r\n+ef\r\n+gh\r\n+ab\r\n+cd\r\n"sv,
      vector_of_pairs<std::string, std::string>{
         {"ef", "gh"},
         {"ab", "cd"}
   });

   // vector
   parse_and_check("|1\r\n+ab\r\n+cd\r\n"sv, std::vector<std::string>{"ab", "cd"});

   // int keys
   parse_and_check(
      "|1\r\n:123\r\n+abc\r\n"sv,
      std::map<int, std::string>{
         {123, "abc"}
   });

   // optional
   parse_and_check(
      "|2\r\n+ab\r\n:1\r\n+cd\r\n_\r\n"sv,
      std::map<std::string, std::optional<int>>{
         {"ab", 1           },
         {"cd", std::nullopt}
   });

   // custom type
   parse_and_check(
      "|1\r\n+magic\r\n+other\r\n"sv,
      std::map<custom_value, custom_value>{
         {custom_value{resp3::type::simple_string, "magic"},
          custom_value{resp3::type::simple_string, "other"}}
   });
}

// Containers with custom allocators, comparison functions and hashes are supported
void test_custom_allocator()
{
   constexpr auto input = "%2\r\n:1\r\n:10\r\n:2\r\n:20\r\n"sv;
   using pair_alloc = custom_allocator<std::pair<int const, int>>;

   parse_and_check(
      input,
      std::map<int, int, std::less<int>, pair_alloc>{
         {1, 10},
         {2, 20}
   });

   parse_and_check(
      input,
      std::multimap<int, int, std::less<int>, pair_alloc>{
         {1, 10},
         {2, 20}
   });

   // TODO: unordered containers with custom allocators should work.
   // impl_map's unordered_map/unordered_multimap specializations lack the mapped type
   // parse_and_check(
   //    input,
   //    std::unordered_map<int, int, std::hash<int>, std::equal_to<int>, pair_alloc>{
   //       {1, 10},
   //       {2, 20}
   // });

   // parse_and_check(
   //    input,
   //    std::unordered_multimap<int, int, std::hash<int>, std::equal_to<int>, pair_alloc>{
   //       {1, 10},
   //       {2, 20}
   // });

   parse_and_check(
      input,
      std::vector<std::pair<int, int>, custom_allocator<std::pair<int, int>>>{
         {1, 10},
         {2, 20}
   });

   parse_and_check(input, std::vector<int, custom_allocator<int>>{1, 10, 2, 20});
}

void test_custom_compare()
{
   constexpr auto input = "%2\r\n:1\r\n:10\r\n:2\r\n:20\r\n"sv;

   parse_and_check(
      input,
      std::map<int, int, std::greater<>>{
         {1, 10},
         {2, 20}
   });

   parse_and_check(
      input,
      std::multimap<int, int, std::greater<>>{
         {1, 10},
         {2, 20}
   });
}

void test_custom_hash()
{
   constexpr auto input = "%2\r\n:1\r\n:10\r\n:2\r\n:20\r\n"sv;

   parse_and_check(
      input,
      std::unordered_map<int, int, custom_hash, custom_equal>{
         {1, 10},
         {2, 20}
   });

   parse_and_check(
      input,
      std::unordered_multimap<int, int, custom_hash, custom_equal>{
         {1, 10},
         {2, 20}
   });
}

template <template <class...> class Map>
void test_maps_error()
{
   // Key parsing fails
   check_parse_error<Map<int, int>>("%1\r\n+abc\r\n:1\r\n"sv, error::not_a_number);
   check_parse_error<Map<int, int>>("%1\r\n#t\r\n:1\r\n"sv, error::not_a_number);
   check_parse_error<Map<int, int>>("%1\r\n_\r\n:1\r\n"sv, error::resp3_null);
   // TODO: I'm not convinced that this is the right error code
   check_parse_error<Map<int, int>>("%1\r\n*1\r\n:1\r\n:2\r\n"sv, error::expects_resp3_map);
   check_parse_error<Map<int, int>>("%1\r\n%1\r\n:1\r\n:2\r\n:3\r\n"sv, error::expects_resp3_map);

   // Value parsing fails
   check_parse_error<Map<int, int>>("%1\r\n:1\r\n+abc\r\n"sv, error::not_a_number);
   check_parse_error<Map<int, int>>("%1\r\n:1\r\n#t\r\n"sv, error::not_a_number);
   check_parse_error<Map<int, int>>("%1\r\n:1\r\n_\r\n"sv, error::resp3_null);
   // TODO: see above
   check_parse_error<Map<int, int>>("%1\r\n:1\r\n*1\r\n:2\r\n"sv, error::expects_resp3_map);
   // A nested map in the place of a value used to be written to end()
   check_parse_error<Map<int, int>>("%1\r\n:1\r\n%1\r\n:2\r\n:3\r\n"sv, error::expects_resp3_map);

   // Unrelated RESP3 types. Use strings as keys and values because they accept all types
   using string_map = Map<std::string, std::string>;

   // aggregates, even with an even number of elements
   check_parse_error<string_map>("*2\r\n+ab\r\n+cd\r\n"sv, error::expects_resp3_map);  // array
   check_parse_error<string_map>(">2\r\n+ab\r\n+cd\r\n"sv, error::expects_resp3_map);  // push
   check_parse_error<string_map>("~2\r\n+ab\r\n+cd\r\n"sv, error::expects_resp3_map);  // set

   // simple types
   check_parse_error<string_map>("+ab\r\n"sv, error::expects_resp3_map);    // simple_string
   check_parse_error<string_map>(":42\r\n"sv, error::expects_resp3_map);    // number
   check_parse_error<string_map>(",4.2\r\n"sv, error::expects_resp3_map);   // doublean
   check_parse_error<string_map>("#t\r\n"sv, error::expects_resp3_map);     // boolean
   check_parse_error<string_map>("(1234\r\n"sv, error::expects_resp3_map);  // big_number
   check_parse_error<string_map>(
      "=7\r\ntxt:abc\r\n"sv,
      error::expects_resp3_map);                                               // verbatim_string
   check_parse_error<string_map>("$2\r\nab\r\n"sv, error::expects_resp3_map);  // blob_string
   // the streamed_string node has depth 1 and is not an aggregate
   check_parse_error<string_map>(
      "$?\r\n;2\r\nab\r\n;2\r\ncd\r\n;0\r\n"sv,
      error::expects_resp3_map);  // streamed_string
   check_parse_error<string_map>(
      ";2\r\nab\r\n"sv,
      error::expects_resp3_map);  // streamed_string_part
}

// In a transaction the map is an element of an array, so its depth is not zero
template <template <class...> class Map>
void test_maps_in_transaction()
{
   using map_type = Map<std::string, int>;

   response<response<std::string, map_type>> resp;
   BOOST_TEST_EQ(
      do_parse("*2\r\n+OK\r\n%2\r\n+k1\r\n:1\r\n+k2\r\n:2\r\n"sv, resp),
      error_code());
   if (BOOST_TEST(std::get<0>(resp).has_value())) {
      auto const& map = std::get<1>(std::get<0>(resp).value());
      if (BOOST_TEST(map.has_value()))
         BOOST_TEST(map.value() == (map_type{{"k1", 1}, {"k2", 2}}));
   }

   // Not a map
   check_parse_error<response<std::string, map_type>>(
      "*2\r\n+OK\r\n:1\r\n"sv,
      error::expects_resp3_map);

   // Nested map
   check_parse_error<response<std::string, map_type>>(
      "*2\r\n+OK\r\n%1\r\n+k1\r\n%1\r\n:1\r\n:2\r\n"sv,
      error::expects_resp3_map);
}

}  // namespace

int main()
{
   test_maps<std::map>();
   test_maps<std::unordered_map>();
   test_maps<std::multimap>();
   test_maps<std::unordered_multimap>();
   test_maps<vector_of_pairs>();
   test_duplicate_keys();
   test_several_messages<std::map>();
   test_several_messages<std::unordered_map>();
   test_several_messages<std::multimap>();
   test_several_messages<std::unordered_multimap>();
   test_several_messages<vector_of_pairs>();
   test_attribute();
   test_custom_allocator();
   test_custom_compare();
   test_custom_hash();

   test_maps_error<std::map>();
   test_maps_error<std::unordered_map>();
   test_maps_error<std::multimap>();
   test_maps_error<std::unordered_multimap>();
   test_maps_error<vector_of_pairs>();

   test_maps_in_transaction<std::map>();
   test_maps_in_transaction<std::unordered_map>();
   test_maps_in_transaction<std::multimap>();
   test_maps_in_transaction<std::unordered_multimap>();

   return boost::report_errors();
}
