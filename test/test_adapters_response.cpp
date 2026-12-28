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
#include <boost/redis/ignore.hpp>
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/resp3/type.hpp>
#include <boost/redis/response.hpp>

#include <boost/core/lightweight_test.hpp>
#include <boost/system/error_code.hpp>

#include "std_operators.hpp"

#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <vector>

using namespace boost::redis;
using namespace std::literals;
using boost::redis::adapter::result;
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::system::error_code;

namespace {

// Parses as many top-level messages from the input as elements the response has,
// using a single adapter for all of them.
template <class... Ts>
error_code do_parse(std::string_view from, response<Ts...>& into)
{
   parser p;
   auto adapter = boost_redis_adapt(into);
   for (std::size_t i = 0u; i < sizeof...(Ts); ++i) {
      error_code ec;
      bool done = parse(p, from, adapter, ec);
      if (!done)
         return std::make_error_code(std::errc::bad_message);
      if (ec)
         return ec;
      from.remove_prefix(p.get_consumed());
      p.reset();
   }
   if (!from.empty())
      return std::make_error_code(std::errc::bad_message);
   return {};
}

// The simplest case: a single command
void test_single_element()
{
   response<int> resp;

   BOOST_TEST_EQ(do_parse(":42\r\n"sv, resp), error_code());
   auto const& [c0] = resp;
   BOOST_TEST_EQ(c0, result<int>(42));
}

// Several commands, each one using a different adapter
void test_different_adapters()
{
   // Messages after an aggregate must be assigned to the right adapter.
   constexpr auto input =
      "+OK\r\n"
      ":42\r\n"
      "*2\r\n+a\r\n+b\r\n"
      "%2\r\n+k1\r\n:1\r\n+k2\r\n:2\r\n"
      "~1\r\n+x\r\n"
      "$5\r\nhello\r\n"sv;

   response<
      std::string,
      int,
      std::vector<std::string>,
      std::map<std::string, int>,
      std::set<std::string>,
      std::string>
      resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& [c0, c1, c2, c3, c4, c5] = resp;
   BOOST_TEST_EQ(c0, result<std::string>("OK"));
   BOOST_TEST_EQ(c1, result<int>(42));
   BOOST_TEST_EQ(c2, result<std::vector<std::string>>(std::vector<std::string>{"a", "b"}));
   BOOST_TEST_EQ(
      c3,
      (result<std::map<std::string, int>>({
         {"k1", 1},
         {"k2", 2}
   })));
   BOOST_TEST_EQ(c4, result<std::set<std::string>>({"x"}));
   BOOST_TEST_EQ(c5, result<std::string>("hello"));
}

// The usual conversions for the element types apply. Optionals work
void test_conversions_optional()
{
   constexpr auto input = "$2\r\n10\r\n_\r\n$2\r\nab\r\n"sv;

   response<int, std::optional<std::string>, std::optional<std::string>> resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& [c0, c1, c2] = resp;
   BOOST_TEST_EQ(c0, result<int>(10));  // int stored as a string
   BOOST_TEST_EQ(c1, result<std::optional<std::string>>(std::nullopt));
   BOOST_TEST_EQ(c2, result<std::optional<std::string>>("ab"));
}

// ignore_t works
void test_ignore()
{
   constexpr auto input = "*2\r\n+a\r\n+b\r\n+k\r\n:1\r\n"sv;

   response<ignore_t, ignore_t, int> resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& [c0, c1, c2] = resp;
   BOOST_TEST(c0.has_value());
   BOOST_TEST(c1.has_value());
   BOOST_TEST_EQ(c2, result<int>(1));
}

// Several commands using the same adapter type
void test_repeated_adapters_scalars()
{
   response<int, int, int> resp;

   BOOST_TEST_EQ(do_parse(":1\r\n:2\r\n:3\r\n"sv, resp), error_code());
   auto const& [c0, c1, c2] = resp;
   BOOST_TEST_EQ(c0, result<int>(1));
   BOOST_TEST_EQ(c1, result<int>(2));
   BOOST_TEST_EQ(c2, result<int>(3));
}

void test_repeated_adapters_aggregates()
{
   response<std::vector<std::string>, std::vector<std::string>, std::vector<std::string>> resp;

   BOOST_TEST_EQ(do_parse("*1\r\n+a\r\n*0\r\n*2\r\n+b\r\n+c\r\n"sv, resp), error_code());
   auto const& [c0, c1, c2] = resp;
   BOOST_TEST_EQ(c0, result<std::vector<std::string>>({"a"}));
   BOOST_TEST_EQ(c1, result<std::vector<std::string>>({}));
   BOOST_TEST_EQ(c2, result<std::vector<std::string>>(std::vector<std::string>{"b", "c"}));
}

// An empty command reply doesn't consume the messages that follow it
void test_empty_reply()
{
   // SADD, SDIFF (yielding an empty set), ECHO, DEL
   constexpr auto input = ":1\r\n~0\r\n$25\r\nthis_should_not_be_in_set\r\n:2\r\n"sv;

   response<int, std::vector<std::string>, std::string, int> resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& [c0, c1, c2, c3] = resp;
   BOOST_TEST_EQ(c0, result<int>(1));
   BOOST_TEST_EQ(c1, result<std::vector<std::string>>({}));
   BOOST_TEST_EQ(c2, result<std::string>("this_should_not_be_in_set"));
   BOOST_TEST_EQ(c3, result<int>(2));
}

// A command fails, but others succeed.
// Errors are stored in the result for the individual command
void test_error_one_command()
{
   constexpr auto input =
      "+OK\r\n"
      "-WRONGTYPE Operation against a key holding the wrong kind of value\r\n"
      ":1\r\n"sv;

   response<std::string, int, int> resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& [c0, c1, c2] = resp;
   BOOST_TEST_EQ(c0, result<std::string>("OK"));
   BOOST_TEST_EQ(
      c1,
      result<int>(adapter::error{
         resp3::type::simple_error,
         "WRONGTYPE Operation against a key holding the wrong kind of value"}));
   BOOST_TEST_EQ(c2, result<int>(1));
}

void test_error_several_commands()
{
   constexpr auto input =
      "-ERR a\r\n"
      "*2\r\n+a\r\n+b\r\n"
      "!5\r\nERR b\r\n"
      "-ERR c\r\n"
      ":1\r\n"sv;

   response<
      std::vector<std::string>,
      std::vector<std::string>,
      std::string,
      std::map<std::string, std::string>,
      int>
      resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& [c0, c1, c2, c3, c4] = resp;
   BOOST_TEST_EQ(
      c0,
      result<std::vector<std::string>>(adapter::error{resp3::type::simple_error, "ERR a"}));
   BOOST_TEST_EQ(c1, result<std::vector<std::string>>(std::vector<std::string>{"a", "b"}));
   BOOST_TEST_EQ(c2, result<std::string>(adapter::error{resp3::type::blob_error, "ERR b"}));
   BOOST_TEST_EQ(
      c3,
      (result<std::map<std::string, std::string>>(
         adapter::error{resp3::type::simple_error, "ERR c"})));
   BOOST_TEST_EQ(c4, result<int>(1));
}

// A NULL received by a non-optional type is stored as an error, too
void test_command_null()
{
   response<std::string, int, std::vector<int>> resp;

   BOOST_TEST_EQ(do_parse("_\r\n:1\r\n_\r\n"sv, resp), error_code());
   auto const& [c0, c1, c2] = resp;
   BOOST_TEST_EQ(c0, result<std::string>(adapter::error{resp3::type::null, ""}));
   BOOST_TEST_EQ(c1, result<int>(1));
   BOOST_TEST_EQ(c2, result<std::vector<int>>(adapter::error{resp3::type::null, ""}));
}

// If an element fails parsing, the error is propagated
void test_values_error_scalar()
{
   response<int, int> resp;
   BOOST_TEST_EQ(do_parse(":1\r\n+abc\r\n"sv, resp), error_code(error::not_a_number));
}

void test_values_error_aggregate()
{
   response<std::set<std::string>, int> resp;
   BOOST_TEST_EQ(do_parse("*1\r\n+a\r\n:1\r\n"sv, resp), error_code(error::expects_resp3_set));
}

}  // namespace

int main()
{
   test_single_element();
   test_different_adapters();
   test_conversions_optional();
   test_ignore();

   test_repeated_adapters_scalars();
   test_repeated_adapters_aggregates();
   test_empty_reply();

   test_error_one_command();
   test_error_several_commands();
   test_command_null();

   test_values_error_scalar();
   test_values_error_aggregate();

   return boost::report_errors();
}
