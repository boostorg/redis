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

#include <boost/assert/source_location.hpp>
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
   // Elements after an aggregate must be assigned to the right adapter
   // (https://github.com/boostorg/redis/issues/210).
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
   auto const& [exec] = resp;
   if (!BOOST_TEST(exec.has_value()))
      return;
   auto const& [c0, c1, c2, c3, c4, c5] = *exec;
   BOOST_TEST_EQ(c0, result<std::string>("OK"));
   BOOST_TEST_EQ(c1, result<int>(42));
   BOOST_TEST_EQ(c2, result<std::vector<std::string>>({"a", "b"}));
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
   constexpr auto input = "*3\r\n$2\r\n10\r\n_\r\n$2\r\nab\r\n"sv;

   response<response<int, std::optional<std::string>, std::optional<std::string>>> resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& [exec] = resp;
   if (!BOOST_TEST(exec.has_value()))
      return;
   auto const& [c0, c1, c2] = *exec;
   BOOST_TEST_EQ(c0, result<int>(10));  // int stored as a string
   BOOST_TEST_EQ(c1, result<std::optional<std::string>>(std::nullopt));
   BOOST_TEST_EQ(c2, result<std::optional<std::string>>("ab"));
}

// ignore_t works
void test_ignore()
{
   constexpr auto input = "*3\r\n*2\r\n+a\r\n+b\r\n+k\r\n:1\r\n"sv;

   response<response<ignore_t, ignore_t, int>> resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& [exec] = resp;
   if (!BOOST_TEST(exec.has_value()))
      return;
   auto const& [c0, c1, c2] = *exec;
   BOOST_TEST(c0.has_value());
   BOOST_TEST(c1.has_value());
   BOOST_TEST_EQ(c2, result<int>(1));
}

// A transaction where several commands use the same adapter type
void test_repeated_adapters_scalars()
{
   response<response<int, int, int>> resp;

   BOOST_TEST_EQ(do_parse("*3\r\n:1\r\n:2\r\n:3\r\n"sv, resp), error_code());
   auto const& [exec] = resp;
   if (!BOOST_TEST(exec.has_value()))
      return;
   auto const& [c0, c1, c2] = *exec;
   BOOST_TEST_EQ(c0, result<int>(1));
   BOOST_TEST_EQ(c1, result<int>(2));
   BOOST_TEST_EQ(c2, result<int>(3));
}

void test_repeated_adapters_aggregates()
{
   response<response<std::vector<std::string>, std::vector<std::string>, std::vector<std::string>>>
      resp;

   BOOST_TEST_EQ(do_parse("*3\r\n*1\r\n+a\r\n*0\r\n*2\r\n+b\r\n+c\r\n"sv, resp), error_code());
   auto const& [exec] = resp;
   if (!BOOST_TEST(exec.has_value()))
      return;
   auto const& [c0, c1, c2] = *exec;
   BOOST_TEST_EQ(c0, result<std::vector<std::string>>({"a"}));
   BOOST_TEST_EQ(c1, result<std::vector<std::string>>({}));
   BOOST_TEST_EQ(c2, result<std::vector<std::string>>({"b", "c"}));
}

// An empty aggregate doesn't consume the elements that follow it
// (https://github.com/boostorg/redis/issues/210)
void test_empty_aggregate()
{
   // MULTI, SADD, SDIFF (yielding an empty set), ECHO, DEL, EXEC
   constexpr auto input = "*4\r\n:1\r\n~0\r\n$25\r\nthis_should_not_be_in_set\r\n:2\r\n"sv;

   response<response<int, std::vector<std::string>, std::string, int>> resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& [exec] = resp;
   if (!BOOST_TEST(exec.has_value()))
      return;
   auto const& [c0, c1, c2, c3] = *exec;
   BOOST_TEST_EQ(c0, result<int>(1));
   BOOST_TEST_EQ(c1, result<std::vector<std::string>>({}));
   BOOST_TEST_EQ(c2, result<std::string>("this_should_not_be_in_set"));
   BOOST_TEST_EQ(c3, result<int>(2));
}

// Any aggregate type is accepted, not only arrays.
// Maps and attributes are flattened (key, value, key, value...).
// TODO: it's unclear whether this should succeed, since EXEC always returns an array.
void do_test_aggregate_type(
   std::string_view input,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<response<std::string, int, std::string, int>> resp;

   bool ok = BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& [exec] = resp;
   if (ok && BOOST_TEST(exec.has_value())) {
      auto const& [c0, c1, c2, c3] = *exec;
      ok &= BOOST_TEST_EQ(c0, result<std::string>("k1"));
      ok &= BOOST_TEST_EQ(c1, result<int>(1));
      ok &= BOOST_TEST_EQ(c2, result<std::string>("k2"));
      ok &= BOOST_TEST_EQ(c3, result<int>(2));
   } else {
      ok = false;
   }

   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

void test_other_aggregate_types()
{
   do_test_aggregate_type("*4\r\n+k1\r\n:1\r\n+k2\r\n:2\r\n"sv);  // array
   do_test_aggregate_type("%2\r\n+k1\r\n:1\r\n+k2\r\n:2\r\n"sv);  // map
   do_test_aggregate_type("|2\r\n+k1\r\n:1\r\n+k2\r\n:2\r\n"sv);  // attribute
   do_test_aggregate_type("~4\r\n+k1\r\n:1\r\n+k2\r\n:2\r\n"sv);  // set
   do_test_aggregate_type(">4\r\n+k1\r\n:1\r\n+k2\r\n:2\r\n"sv);  // push
}

// A transaction where a command fails, but others succeed.
// Errors are stored in the result for the individual command
void test_error_one_command()
{
   constexpr auto input =
      "*3\r\n"
      "+OK\r\n"
      "-WRONGTYPE Operation against a key holding the wrong kind of value\r\n"
      ":1\r\n"sv;

   response<response<std::string, int, int>> resp;

   BOOST_TEST_EQ(do_parse(input, resp), error_code());
   auto const& [exec] = resp;
   if (!BOOST_TEST(exec.has_value()))
      return;
   auto const& [c0, c1, c2] = *exec;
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
   auto const& [exec] = resp;
   if (!BOOST_TEST(exec.has_value()))
      return;
   auto const& [c0, c1, c2, c3, c4] = *exec;
   BOOST_TEST_EQ(
      c0,
      result<std::vector<std::string>>(adapter::error{resp3::type::simple_error, "ERR a"}));
   BOOST_TEST_EQ(c1, result<std::vector<std::string>>({"a", "b"}));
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
   response<response<std::string, int, std::vector<int>>> resp;

   BOOST_TEST_EQ(do_parse("*3\r\n_\r\n:1\r\n_\r\n"sv, resp), error_code());
   auto const& [exec] = resp;
   if (!BOOST_TEST(exec.has_value()))
      return;
   auto const& [c0, c1, c2] = *exec;
   BOOST_TEST_EQ(c0, result<std::string>(adapter::error{resp3::type::null, ""}));
   BOOST_TEST_EQ(c1, result<int>(1));
   BOOST_TEST_EQ(c2, result<std::vector<int>>(adapter::error{resp3::type::null, ""}));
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
   // auto const& [exec] = resp;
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
   // auto const& [exec] = resp;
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
   // auto const& [exec] = resp;
   // BOOST_TEST(exec.has_value());
   // BOOST_TEST(!exec.value().has_value());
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

// For maps and attributes, each entry counts as two elements
void test_size_mismatch_map()
{
   response<response<std::string, int>> resp;
   BOOST_TEST_EQ(
      do_parse("%2\r\n+k1\r\n:1\r\n+k2\r\n:2\r\n"sv, resp),
      error_code(error::incompatible_size));
}

void test_size_mismatch_attribute()
{
   response<response<std::string, int, std::string>> resp;
   BOOST_TEST_EQ(do_parse("|1\r\n+k1\r\n:1\r\n"sv, resp), error_code(error::incompatible_size));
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
   test_conversions_optional();
   test_ignore();

   test_repeated_adapters_scalars();
   test_repeated_adapters_aggregates();
   test_empty_aggregate();

   test_other_aggregate_types();

   test_error_one_command();
   test_error_several_commands();
   test_command_null();

   test_transaction_aborted();
   test_watch_null();
   test_watch_null_optional();

   test_size_mismatch_too_few();
   test_size_mismatch_too_many();
   test_size_mismatch_empty();
   test_size_mismatch_map();
   test_size_mismatch_attribute();

   test_values_error_scalar();
   test_values_error_aggregate();

   return boost::report_errors();
}
