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

// Exhaustively checks that adapters work with incremental parsing.
// This is in a separate file because its runtime is high.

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
   for (auto i = 0u; i < size; ++i) {
      auto const res = parse(p, parts.at(i), adapter, ec);
      if (ec) {
         return {};
      }
      // True only for the last element.
      BOOST_TEST(((i + 1) == size) == res);
      p.rewind();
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
// 17 chars the runtime is still reasonable which still allows testing a
// framented map key in the first element.
constexpr std::size_t default_n_partitions(std::size_t msg_size)
{
   constexpr std::size_t max = 17ULL;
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
         std::cout
            << "Failed for input: " << parts
            << " (" << v << ")" << std::endl;
         return;
      }

      if (!BOOST_TEST_EQ(resp, expected_value)) {
         std::cout
            << "Failed for input: " << parts
            << " (" << v << ")" << std::endl;
         return;
      }
   }
}

// Test type::number can be received in the following data types
//
//   - int
//   - unsigned
//   - std::option<int>
//
void test_adapter_number()
{
   {
      using Value = int;
      auto const msg = ":12345\r\n"sv;
      response<Value> resp = Value {12345};
      check_all_partitions(msg, resp);
   }

   {
      using Value = int;
      auto const msg = ":-12345\r\n"sv;
      response<Value> resp = Value {-12345};
      check_all_partitions(msg, resp);
   }

   {
      using Value = unsigned;
      auto const msg = ":-12345\r\n"sv;
      check_all_partitions(msg, response<Value>{}, error::not_a_number);
   }

   {
      using Value = std::optional<int>;
      auto const msg = ":12345\r\n"sv;
      response<Value> resp = Value {12345};
      check_all_partitions(msg, resp);
   }
}

// Test type::big_number can be received in the following data types
//
//   - std::string
//   - std::option<std::string>
//
void test_adapter_big_number()
{
   {
      using Value = std::string;
      auto const msg = "(-123456789123456789123456789\r\n"sv;
      response<Value> resp = Value {"-123456789123456789123456789"};
      check_all_partitions(msg, resp);
   }

   {
      using Value = std::string;
      auto const msg = "(-12345abc6789\r\n"sv;
      check_all_partitions(msg, response<Value>{}, error::not_a_number);
   }
}

// Test type::boolean can be received in the following data types
//
//   - std::bool
//   - std::option<bool>
//
void test_adapter_boolean()
{
   {
      using Value = bool;
      auto const msg = "#f\r\n"sv;
      response<Value> value = false;
      check_all_partitions(msg, value);
   }

   {
      using Value = bool;
      auto const msg = "#t\r\n"sv;
      response<Value> value = true;
      check_all_partitions(msg, value);
   }

   {
      using Value = std::optional<bool>;
      auto const msg = "#f\r\n"sv;
      response<Value> value = false;
      check_all_partitions(msg, value);
   }

   {
      using Value = std::optional<bool>;
      auto const msg = "#t\r\n"sv;
      response<Value> value = true;
      check_all_partitions(msg, value);
   }
}

// Test type::simple_string can be received in the following data types
//
//   - std::string
//   - std::option<std::string>
//
void test_adapter_simple_string()
{
   {
      using Value = std::string;
      auto const msg = "+abc\r\n"sv;
      response<Value> value = "abc";
      check_all_partitions(msg, value);
   }

   {
      using Value = std::optional<std::string>;
      auto const msg = "+abc\r\n"sv;
      response<Value> value = "abc";
      check_all_partitions(msg, value);
   }
}

// Test type::blob_string can be received in the following data types
//
//   - std::string
//
void test_adapter_blob_string()
{
   using Value = std::string;

   {
      auto const msg = "$3\r\nabc\r\n"sv;
      response<Value> value = "abc";
      check_all_partitions(msg, value);
   }

   {
      auto const msg = "$a\r\nabc\r\n"sv;
      check_all_partitions(msg, response<Value>{}, error::not_a_number);
   }
}

void test_adapter_blob_error()
{
   {
      using Value = int;
      auto const msg = "!12\r\nSome message\r\n"sv;
      response<Value> resp = adapter::error{type::blob_error, "Some message"};
      check_all_partitions(msg, resp);
   }
}

// Test if type::set can be received in the following data types
//
//   - std::vector<int>
//
void test_adapter_set()
{
   {
      using Value = std::vector<int>;
      auto const msg = "~2\r\n:123\r\n:456\r\n"sv;
      response<Value> value = Value {{123, 456}};
      check_all_partitions(msg, value);
   }

   // TODO
   //{
   //   using Value = std::set<int>;
   //   auto const msg = "~1\r\n:123\r\n:456\r\n"sv;
   //   response<Value> value = Value {{123, 456}};
   //   check_all_partitions(msg, value);
   //}
}

// Test if type::map can be received in the following data types
//
//   - std::map<int, int>
//   - std::map<int, std::optional<int>>
//   - std::map<int, std::string>
//   - std::map<std::string, int>
//   - std::map<std::string, std::string>
//   - std::multimap<std::string, std::string>
//   - std::unordered_map<std::string, std::string>
//   - std::unordered_multimap<std::string, std::string>
//   - std::vector<std::pair<std::string, std::string>>
//   - std::vector<std::string>
//
void test_adapter_map()
{
   {
      // int from resp3 type::number.
      using Value = std::map<int, int>;
      auto const msg = "%1\r\n:123\r\n:456\r\n"sv;
      response<Value> value = Value {{123, 456}};
      check_all_partitions(msg, value);
   }

   {
      // int from a type::simple_string.
      using Value = std::map<int, int>;
      auto const msg = "%1\r\n:123\r\n:456\r\n"sv;
      response<Value> resp = Value {{123, 456}};
      check_all_partitions(msg, resp);
   }

   {
      using Value = std::vector<std::string>;
      auto const msg = "%1\r\n+123\r\n+456\r\n"sv;
      response<Value> resp = Value {"123", "456"};
      check_all_partitions(msg, resp);
   }

   {
      using Value = std::vector<std::pair<std::string, std::string>>;
      auto const msg = "%1\r\n+123\r\n+456\r\n"sv;
      response<Value> resp = Value {{"123", "456"}};
      check_all_partitions(msg, resp);
   }

   {
      using Value = std::map<int, std::optional<int>>;
      auto const msg = "%1\r\n:123\r\n:456\r\n"sv;
      response<Value> value = Value {{123, {456}}};
      check_all_partitions(msg, value);
   }

   {
      using Value = std::map<int, std::optional<int>>;
      auto const msg = "%1\r\n:123\r\n_\r\n"sv;
      response<Value> value = Value {{123, std::nullopt}};
      check_all_partitions(msg, value);
   }

   {
      using Value = std::map<int, std::string>;
      auto const msg = "%1\r\n:123\r\n+abc\r\n"sv;
      response<Value> value = Value {{123, "abc"}};
      check_all_partitions(msg, value);
   }

   {
      using Value = std::map<std::string, int>;
      auto const msg = "%1\r\n+abc\r\n:123\r\n"sv;
      response<Value> value = Value {{"abc", 123}};
      check_all_partitions(msg, value);
   }

   {  // Test if it overwrites an existing key.
      using Value = std::map<std::string, std::string>;
      auto const msg = "%2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv;
      response<Value> value = Value {{"ab", "ef"}};
      check_all_partitions(msg, value);
   }

   {  // The adapter should be able to deal with duplicate values.
      using Value = std::multimap<std::string, std::string>;
      auto const msg = "%2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv;
      response<Value> value = Value {{"ab", "cd"}, {"ab", "ef"}};
      check_all_partitions(msg, value);
   }

   {
      using Value = std::unordered_map<std::string, std::string>;
      auto const msg = "%2\r\n+ab\r\n+cd\r\n+ef\r\n+gh\r\n"sv;
      response<Value> value = Value {{"ab", "cd"}, {"ef", "gh"}};
      check_all_partitions(msg, value);
   }

   {  // The adapter should be able to deal with duplicate values.
      using Value = std::unordered_multimap<std::string, std::string>;
      auto const msg = "%2\r\n+ab\r\n+cd\r\n+ab\r\n+ef\r\n"sv;
      response<Value> value = Value {{"ab", "cd"}, {"ab", "ef"}};
      check_all_partitions(msg, value);
   }
}

// Test if type::attribut can be received in the following data types
//
//   - std::vector<std::pair<std::string, std::string>>
//
void test_adapter_attribute()
{
   {
      using Value = std::vector<std::pair<std::string, std::string>>;
      auto const msg = "|1\r\n+abc\r\n+abc\r\n"sv;
      response<Value> const value = Value {{{"abc"}, {"abc"}}};
      check_all_partitions(msg, value);
   }
}

// Test if type::array can be received in the following data types
//
//   - std::vector<int>
//   - std::vector<std::string>
//
void test_adapter_array()
{
   {
      using Value = std::vector<int>;
      auto const msg = "*2\r\n:123\r\n:456\r\n"sv;
      response<Value> const value = Value {123, 456};
      check_all_partitions(msg, value);
   }

   {
      using Value = std::vector<std::string>;
      auto const msg = "*3\r\n$3\r\n123\r\n+456\r\n:12\r\n"sv;
      response<Value> const value = Value {"123", "456", "12"};
      check_all_partitions(msg, value);
   }

   {
      using Value = std::vector<std::string>;
      auto const msg = "*2\r\n$3\r\nabc\r\n$3\r\nabc\r\n"sv;
      response<Value> const value = Value {{"abc"}, {"abc"}};
      check_all_partitions(msg, value);
   }
}

// Test if type::push can be received in the following data types
//
//   - std::vector<std::string>
//
void test_adapter_push()
{
   {
      using Value = std::vector<std::string>;
      auto const msg4 = ">2\r\n+123\r\n+456\r\n"sv;
      response<Value> const value = Value {"123", "456"};
      check_all_partitions(msg4, value);
   }
}

void test_adapter_null()
{
   auto const msg = "_\r\n"sv;

   {
      using Value = std::optional<std::string>;
      response<Value> resp = Value {std::nullopt};
      check_all_partitions(msg, resp);
   }

   {
      using Value = std::string;
      response<Value> resp = adapter::error{type::null, {}};
      check_all_partitions(msg, resp);
   }

   {
      using Value = std::optional<int>;
      response<Value> value = std::nullopt;
      check_all_partitions(msg, value);
   }
}

void test_adapter_simple_error()
{
   {
      using Value = int;
      auto const msg = "-Some message\r\n"sv;
      response<Value> resp = adapter::error{type::simple_error, "Some message"};
      check_all_partitions(msg, resp);
   }

   {
      using Value = std::optional<int>;
      auto const msg = "-Some message\r\n"sv;
      response<Value> resp = adapter::error{type::simple_error, "Some message"};
      check_all_partitions(msg, resp);
   }
}

}  // namespace

int main()
{
   test_adapter_big_number();
   test_adapter_blob_error();
   test_adapter_blob_string();
   test_adapter_boolean();
   test_adapter_null();
   test_adapter_number();
   test_adapter_simple_error();
   test_adapter_simple_string();

   test_adapter_array();
   test_adapter_attribute();
   test_adapter_map();
   test_adapter_push();
   test_adapter_set();

   return boost::report_errors();
}
