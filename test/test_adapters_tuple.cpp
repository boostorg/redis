/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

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

#include <iostream>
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
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::system::error_code;
using boost::redis::adapter::result;

// Tuples (as in response<response<T1, T2...>>) are used to handle transactions
// (https://redis.io/docs/latest/develop/using-commands/transactions/).
// MULTI's response may be:
//   - An array, each element being one command's response.
//     This array might contain error responses, if individual commands failed.
//   - An error, if EXEC itself failed.
//   - A NULL, if a WATCH'ed key was modified during the transaction.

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

// A transaction with several commands, each one using a different adapter
void test_different_adapters()
{
   // SET, INCR, LRANGE, HGETALL, SMEMBERS, GET.
   // Elements after an aggregate must be assigned to the right adapter.
   constexpr auto input =
      "*6\r\n"
      "+OK\r\n"
      ":42\r\n"
      "*2\r\n+a\r\n+b\r\n"
      "%2\r\n+k1\r\n:1\r\n+k2\r\n:2\r\n"
      "~1\r\n+x\r\n"
      "$5\r\nhello\r\n"sv;

   response<response<
      std::string,
      int,
      std::vector<std::string>,
      std::map<std::string, int>,
      std::set<std::string>,
      std::string>>
      resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& exec = std::get<0>(resp);
   if (!BOOST_TEST(exec.has_value()))
      return;
   BOOST_TEST_EQ(std::get<0>(*exec), result<std::string>("OK"));
   BOOST_TEST_EQ(std::get<1>(*exec), result<int>(42));
   BOOST_TEST_EQ(std::get<2>(*exec), result<std::vector<std::string>>({"a", "b"}));
   BOOST_TEST_EQ(
      std::get<3>(*exec),
      (result<std::map<std::string, int>>({
         {"k1", 1},
         {"k2", 2}
   })));
   BOOST_TEST_EQ(std::get<4>(*exec), result<std::set<std::string>>({"x"}));
   BOOST_TEST_EQ(std::get<5>(*exec), result<std::string>("hello"));
}

// The usual conversions for the element types apply. Optionals and ignore work
void test_conversions_optional_ignore()
{
   // GET (int stored as a string), GET (missing key), GET (existing key), SET (ignored)
   constexpr auto input = "*4\r\n$2\r\n10\r\n_\r\n$2\r\nab\r\n+OK\r\n"sv;

   response<response<int, std::optional<std::string>, std::optional<std::string>, ignore_t>> resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& exec = std::get<0>(resp);
   if (!BOOST_TEST(exec.has_value()))
      return;
   BOOST_TEST_EQ(std::get<0>(*exec), result<int>(10));
   BOOST_TEST_EQ(std::get<1>(*exec), result<std::optional<std::string>>(std::nullopt));
   BOOST_TEST_EQ(std::get<2>(*exec), result<std::optional<std::string>>("ab"));
   BOOST_TEST(std::get<3>(*exec).has_value());
}

// ignore_t can also be used for aggregates
void test_ignore_aggregates()
{
   constexpr auto input = "*3\r\n*2\r\n+a\r\n+b\r\n%1\r\n+k\r\n+v\r\n:1\r\n"sv;

   response<response<ignore_t, ignore_t, int>> resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& exec = std::get<0>(resp);
   if (!BOOST_TEST(exec.has_value()))
      return;
   BOOST_TEST(std::get<0>(*exec).has_value());
   BOOST_TEST(std::get<1>(*exec).has_value());
   BOOST_TEST_EQ(std::get<2>(*exec), result<int>(1));
}

// A transaction where several commands use the same adapter type: scalars
void test_repeated_adapters_scalars()
{
   // INCR, INCR, INCR
   response<response<int, int, int>> resp;

   BOOST_TEST_EQ(do_parse("*3\r\n:1\r\n:2\r\n:3\r\n"sv, resp), error_code());
   auto const& exec = std::get<0>(resp);
   if (!BOOST_TEST(exec.has_value()))
      return;
   BOOST_TEST_EQ(std::get<0>(*exec), result<int>(1));
   BOOST_TEST_EQ(std::get<1>(*exec), result<int>(2));
   BOOST_TEST_EQ(std::get<2>(*exec), result<int>(3));
}

// A transaction where several commands use the same adapter type: aggregates.
// Includes an empty aggregate
void test_repeated_adapters_aggregates()
{
   // LRANGE, LRANGE, LRANGE
   response<response<std::vector<std::string>, std::vector<std::string>, std::vector<std::string>>>
      resp;

   BOOST_TEST_EQ(do_parse("*3\r\n*1\r\n+a\r\n*0\r\n*2\r\n+b\r\n+c\r\n"sv, resp), error_code());
   auto const& exec = std::get<0>(resp);
   if (!BOOST_TEST(exec.has_value()))
      return;
   BOOST_TEST_EQ(std::get<0>(*exec), result<std::vector<std::string>>({"a"}));
   BOOST_TEST_EQ(std::get<1>(*exec), result<std::vector<std::string>>({}));
   BOOST_TEST_EQ(std::get<2>(*exec), result<std::vector<std::string>>({"b", "c"}));
}

// A transaction where a command fails, but others succeed.
// Errors are stored in the result for the individual command
void test_one_command_error()
{
   constexpr auto input =
      "*3\r\n"
      "+OK\r\n"
      "-WRONGTYPE Operation against a key holding the wrong kind of value\r\n"
      ":1\r\n"sv;

   response<response<std::string, int, int>> resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& exec = std::get<0>(resp);
   if (!BOOST_TEST(exec.has_value()))
      return;
   BOOST_TEST_EQ(std::get<0>(*exec), result<std::string>("OK"));
   BOOST_TEST_EQ(
      std::get<1>(*exec),
      result<int>(adapter::error{
         resp3::type::simple_error,
         "WRONGTYPE Operation against a key holding the wrong kind of value"}));
   BOOST_TEST_EQ(std::get<2>(*exec), result<int>(1));
}

// Several commands fail, including commands that would return aggregates.
// Elements after an error must be assigned to the right adapter
void test_several_commands_error()
{
   constexpr auto input =
      "*5\r\n"
      "-ERR a\r\n"
      "*2\r\n+a\r\n+b\r\n"
      "!5\r\nERR b\r\n"
      "-ERR c\r\n"
      ":1\r\n"sv;

   response<response<
      std::vector<std::string>,
      std::vector<std::string>,
      std::string,
      std::map<std::string, std::string>,
      int>>
      resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& exec = std::get<0>(resp);
   if (!BOOST_TEST(exec.has_value()))
      return;
   BOOST_TEST_EQ(
      std::get<0>(*exec),
      result<std::vector<std::string>>(adapter::error{resp3::type::simple_error, "ERR a"}));
   BOOST_TEST_EQ(std::get<1>(*exec), result<std::vector<std::string>>({"a", "b"}));
   BOOST_TEST_EQ(
      std::get<2>(*exec),
      result<std::string>(adapter::error{resp3::type::blob_error, "ERR b"}));
   BOOST_TEST_EQ(
      std::get<3>(*exec),
      (result<std::map<std::string, std::string>>(
         adapter::error{resp3::type::simple_error, "ERR c"})));
   BOOST_TEST_EQ(std::get<4>(*exec), result<int>(1));
}

// A NULL received by a non-optional type is stored as an error, too
void test_command_null()
{
   response<response<std::string, int>> resp;

   BOOST_TEST_EQ(do_parse("*2\r\n_\r\n:1\r\n"sv, resp), error_code());
   auto const& exec = std::get<0>(resp);
   if (!BOOST_TEST(exec.has_value()))
      return;
   BOOST_TEST_EQ(std::get<0>(*exec), result<std::string>(adapter::error{resp3::type::null, ""}));
   BOOST_TEST_EQ(std::get<1>(*exec), result<int>(1));
}

// A transaction that errors as a whole. This happens when a command fails
// to be queued (e.g. because of a syntax error): EXEC returns an EXECABORT error.
// The error should be stored in the result for the transaction.
void test_transaction_aborted()
{
   // TODO: this fails today with incompatible_size. static_aggregate_adapter
   // only checks the aggregate size of the top-level node, and doesn't handle RESP3 errors
   // constexpr auto input = "-EXECABORT Transaction discarded because of previous errors.\r\n"sv;
   // response<response<std::string, int>> resp;
   // BOOST_TEST_EQ(do_parse(input, resp), error_code());
   // auto const& exec = std::get<0>(resp);
   // BOOST_TEST(exec.has_error());
   // if (exec.has_error()) {
   //    BOOST_TEST_EQ(
   //       exec.error(),
   //       (adapter::error{
   //          resp3::type::simple_error,
   //          "EXECABORT Transaction discarded because of previous errors."}));
   // }
}

// A transaction that doesn't execute because a WATCH'ed key changed:
// EXEC returns NULL. Like other non-optional types, this should be stored as an error.
void test_watch_null()
{
   // TODO: this fails today with incompatible_size. static_aggregate_adapter
   // only checks the aggregate size of the top-level node, and doesn't handle RESP3 nulls
   // response<response<std::string, int>> resp;
   // BOOST_TEST_EQ(do_parse("_\r\n"sv, resp), error_code());
   // auto const& exec = std::get<0>(resp);
   // BOOST_TEST(exec.has_error());
   // if (exec.has_error()) {
   //    BOOST_TEST_EQ(exec.error(), (adapter::error{resp3::type::null, ""}));
   // }
}

// Like test_watch_null, but using an optional, which should yield an empty optional
void test_watch_null_optional()
{
   // TODO: this doesn't compile today, because optional<tuple> is handled by the scalar adapter
   // response<std::optional<response<std::string, int>>> resp;
   // BOOST_TEST_EQ(do_parse("_\r\n"sv, resp), error_code());
   // BOOST_TEST(std::get<0>(resp).has_value());
   // BOOST_TEST(!std::get<0>(resp).value().has_value());
}

// The number of elements in the response must match the tuple size
void test_size_mismatch_too_few()
{
   response<response<int, int, int>> resp;
   BOOST_TEST_EQ(do_parse("*2\r\n:1\r\n:2\r\n"sv, resp), error_code(error::incompatible_size));
}

void test_size_mismatch_too_many()
{
   response<response<int, int, int>> resp;
   BOOST_TEST_EQ(
      do_parse("*4\r\n:1\r\n:2\r\n:3\r\n:4\r\n"sv, resp),
      error_code(error::incompatible_size));
}

void test_size_mismatch_empty()
{
   response<response<int, int, int>> resp;
   BOOST_TEST_EQ(do_parse("*0\r\n"sv, resp), error_code(error::incompatible_size));
}

// If an element fails parsing, the error is propagated
void test_values_error_scalar()
{
   response<response<int, int>> resp;
   BOOST_TEST_EQ(do_parse("*2\r\n:1\r\n+abc\r\n"sv, resp), error_code(error::not_a_number));
}

void test_values_error_aggregate()
{
   response<response<std::set<std::string>, int>> resp;
   BOOST_TEST_EQ(
      do_parse("*2\r\n*1\r\n+a\r\n:1\r\n"sv, resp),
      error_code(error::expects_resp3_set));
}

}  // namespace

int main()
{
   test_different_adapters();
   test_conversions_optional_ignore();
   test_ignore_aggregates();
   test_repeated_adapters_scalars();
   test_repeated_adapters_aggregates();
   test_one_command_error();
   test_several_commands_error();
   test_command_null();
   test_transaction_aborted();
   test_watch_null();
   test_watch_null_optional();
   test_size_mismatch_too_few();
   test_size_mismatch_too_many();
   test_size_mismatch_empty();
   test_values_error_scalar();
   test_values_error_aggregate();

   return boost::report_errors();
}
