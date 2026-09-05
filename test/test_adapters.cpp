/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#include <boost/redis/adapter/adapt.hpp>
#include <boost/redis/adapter/any_adapter.hpp>
#include <boost/redis/error.hpp>
#include <boost/redis/request.hpp>
#include <boost/redis/resp3/node.hpp>
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/resp3/type.hpp>
#include <boost/redis/response.hpp>
#include <boost/system/error_code.hpp>

#include <boost/core/lightweight_test.hpp>

#include <iostream>
#include <string>
#include <vector>

#include "sansio_utils.hpp"
#include "print_node.hpp"
#include "std_operators.hpp"

namespace resp3 = boost::redis::resp3;
using namespace boost::redis;
using namespace std::literals;

using boost::redis::error;
using boost::redis::generic_response;
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::system::error_code;
using resp3::node;
using resp3::node_view;
using resp3::to_string;
using resp3::tree;
using resp3::type;

namespace {

// Checks if the patter has the bit at position i set.
bool is_set(std::size_t pattern, std::size_t i)
{
   BOOST_ASSERT(i <= 8 * sizeof pattern);
   return (pattern & (1ULL << i)) != 0ULL;
}

// Converts a bit pattern into a partition
//
//  000110011111 --> {3, 2, 2, 5}
//
std::vector<std::size_t>
make_part_sizes(std::size_t pattern, std::size_t msg_size)
{
   std::vector<std::size_t> ret;

   for (std::size_t i = 0; i < msg_size; ++i) {
      if (i == 0u) {
         ret.push_back(1);
      } else if (is_set(pattern, i) != is_set(pattern, i - 1)) {
         ret.push_back(1);
      } else {
         ret.back() += 1;
      }
   }

   return ret;
}

std::vector<std::string_view>
make_partition(std::string_view msg, std::vector<std::size_t> const& sizes)
{
   std::vector<std::string_view> ret;

   for (auto const size: sizes) {
      auto const part = msg.substr(0, size);
      ret.push_back(part);
      msg.remove_prefix(size);
   }

   return ret;
}

template <class Value>
response<Value>
write_to_resp(
   std::vector<std::string_view> const& parts,
   error_code& ec)
{
   response<Value> resp;
   auto adapter = boost_redis_adapt(resp);
   auto const size = parts.size();
   parser p;

   std::string tmp; // Remove once we have an incremental parser
   for (auto i = 0u; i < size; ++i) {
      tmp += parts.at(i);
      auto const res = parse(p, tmp, adapter, ec);
      if (ec) {
         return {};
      }
      // True only for the last element.
      BOOST_TEST(((i + 1) == size) == res);
   }

   return resp;
}

constexpr std::size_t total_partitions(std::size_t msg_size)
{
   return (1ULL << (msg_size - 1ULL));
}

// The total number of partitions of a string of size n is 2^(n - 1), which is
// not reasonable to test in the CI. This function returns a smaller number
// that still let the tests cover most important cases. It takes into account
// that all non-aggregate types can be covered with 9 bytes, for example
//      
//      1. ":123\r\n"
//      2. "_\r\n"
//      3. "+abc\r\n"
//      4. "$3\r\nabc\r\n"
//
// Strings and number with lenght at least 3 are necessary to simulate socket
// reads that deliver only the value part e.g. "2" in 1. and "b" in 4.
//
// Maps are the aggregates that require the largest number of chars since we need to 
// test the insertion of at least two elements (i.e maps will overwrite the
// same entry while multimaps will add a new object). The smalles viable map is
//
//   "%2\r\n+ab\r\n+cd\r\n+ef\r\n+gh\r\n"
//
// namely 23 chars which is still too large. Measuring locally showed that at
// 18 chars the runtime is still reasonable which still allows testing a
// framented map key in the first element.
constexpr std::size_t default_n_partitions(std::size_t msg_size)
{
   constexpr std::size_t max = 18ULL;
   if (msg_size > max)
      msg_size = max;

   return total_partitions(msg_size);
}

template <class Value>
void
check_all_partitions(
   std::string_view msg,
   response<Value> const& expected_value,
   error_code const& expected_ec = error_code())
{
   std::size_t n_partitions = default_n_partitions(msg.size());
   for (std::size_t v = 0; v < n_partitions; ++v) {
      auto const partition = make_part_sizes(v, msg.size());
      auto const parts = make_partition(msg, partition);

      error_code ec;
      auto const resp = write_to_resp<Value>(parts, ec);
      if (!BOOST_TEST_EQ(ec, expected_ec)) {
         std::cout << "Failed for input: " << parts << std::endl;
         return;
      }

      if (!BOOST_TEST_EQ(resp, expected_value)) {
         std::cout << "Failed for input: " << parts << std::endl;
         return;
      }
   }
}

void test_adapter_simple_string()
{
   using Value = std::string;
   auto const msg = "+ab\r\n"sv;
   response<Value> value = "ab";
   check_all_partitions(msg, value);
}

void test_adapter_unordered_map_string_string()
{
   using Value = std::unordered_map<std::string, std::string>;
   auto const msg = "%2\r\n+ab\r\n+cd\r\n+ef\r\n+gh\r\n"sv;
   response<Value> value = Value {{"ab", "cd"}, {"ef", "gh"}};
   check_all_partitions(msg, value);
}

// The adapter should be able to deal with duplicate values.
void test_adapter_multimap_string_string()
{
   using Value = std::multimap<std::string, std::string>;
   auto const msg = "%2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv;
   response<Value> value = Value {{"ab", "ef"}, {"ab", "cd"}};
   check_all_partitions(msg, value);
}

// The adapter should be able to deal with duplicate values.
void test_adapter_unordered_multimap_string_string()
{
   using Value = std::unordered_multimap<std::string, std::string>;
   auto const msg = "%2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv;
   response<Value> value = Value {{"ab", "cd"}, {"ab", "ef"}};
   check_all_partitions(msg, value);
}

// The map adapter overwrites existing keys.
void test_adapter_map_string_string()
{
   using Value = std::map<std::string, std::string>;
   auto const msg = "%2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv;
   response<Value> value = Value {{"ab", "ef"}};
   check_all_partitions(msg, value);
}

// The adapter can deal with numbers
void test_adapter_map_int_int()
{
   using Value = std::map<int, int>;

   {
      // int from resp3 number.
      auto const msg = "%1\r\n:123\r\n:456\r\n"sv;
      response<Value> value = Value {{123, 456}};
      check_all_partitions(msg, value);
   }
}

void test_adapter_map_int_opt_int()
{
   using Value = std::map<int, std::optional<int>>;

   {
      auto const msg = "%1\r\n:123\r\n:456\r\n"sv;
      response<Value> value = Value {{123, {456}}};
      check_all_partitions(msg, value);
   }

   {
      auto const msg = "%1\r\n:123\r\n_\r\n"sv;
      response<Value> value = Value {{123, std::nullopt}};
      check_all_partitions(msg, value);
   }
}

// The adapter can deal with numbers
void test_adapter_map_int_string()
{
   using Value = std::map<int, std::string>;
   auto const msg = "%1\r\n:123\r\n+abc\r\n"sv;
   response<Value> value = Value {{123, "abc"}};
   check_all_partitions(msg, value);
}

void test_adapter_map_string_int()
{
   using Value = std::map<std::string, int>;
   auto const msg = "%1\r\n+abc\r\n:123\r\n"sv;
   response<Value> value = Value {{"abc", 123}};
   check_all_partitions(msg, value);
}

void test_adapter_vector_string()
{
   using Value = std::vector<std::string>;

   auto const msg1 = "*2\r\n+abc\r\n+abc\r\n"sv;
   auto const msg2 = "*2\r\n$3\r\nabc\r\n$3\r\nabc\r\n"sv;
   auto const msg3 = "%1\r\n+abc\r\n+abc\r\n"sv;
   auto const msg4 = "~2\r\n+abc\r\n+abc\r\n"sv;
   auto const msg5 = ">2\r\n+abc\r\n+abc\r\n"sv;

   response<Value> const value = Value {{"abc"}, {"abc"}};

   check_all_partitions(msg1, value);
   check_all_partitions(msg2, value);
   check_all_partitions(msg3, value);
   check_all_partitions(msg4, value);
   check_all_partitions(msg5, value);
}

void test_adapter_vector_pair_string()
{
   using Value = std::vector<std::pair<std::string, std::string>>;

   auto const msg1 = "%1\r\n+abc\r\n+abc\r\n"sv;
   auto const msg2 = "|1\r\n+abc\r\n+abc\r\n"sv;

   response<Value> const value = Value {{{"abc"}, {"abc"}}};

   check_all_partitions(msg1, value);
   check_all_partitions(msg2, value);
}

void test_adapter_vector_int()
{
   using Value = std::vector<int>;

   auto const msg1 = "*2\r\n:123\r\n:456\r\n"sv;
   auto const msg2 = "%1\r\n:123\r\n:456\r\n"sv;
   auto const msg3 = "~2\r\n:123\r\n:456\r\n"sv;
   auto const msg4 = ">2\r\n:123\r\n:456\r\n"sv;

   response<Value> const value = Value {123, 456};

   check_all_partitions(msg1, value);
   check_all_partitions(msg2, value);
   check_all_partitions(msg3, value);
   check_all_partitions(msg4, value);
}

}  // namespace

int main()
{
   // Simple adapters
   test_adapter_simple_string();

   // Aggregate adapters
   test_adapter_map_int_int();
   test_adapter_map_int_opt_int();
   test_adapter_map_int_string();
   test_adapter_map_string_int();
   test_adapter_map_string_string();
   test_adapter_multimap_string_string();
   test_adapter_unordered_map_string_string();
   test_adapter_unordered_multimap_string_string();

   test_adapter_vector_int();
   test_adapter_vector_pair_string();
   test_adapter_vector_string();

   return boost::report_errors();
}
