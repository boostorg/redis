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
#include <boost/redis/response.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/system/error_code.hpp>

#include <iostream>
#include <string_view>
#include <system_error>

using namespace boost::redis;
using namespace std::literals;
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::system::error_code;
using boost::redis::adapter::result;

// ignore_t, result<ignore_t> and response<ignore_t> discard any response, but report
// errors and NULLs via the error code. result<ignore_t> and response<ignore_t> don't
// set the result on error (probably to make the interaction with response<X, ignore_t> easier).

namespace {

template <class T>
error_code do_parse(std::string_view from, T& into)
{
   parser p;
   error_code ec;
   // ignore_t lives in namespace std, so ADL doesn't find boost_redis_adapt
   auto adapter = adapter::boost_redis_adapt(into);
   bool done = parse(p, from, adapter, ec);
   if (!done)
      return std::make_error_code(std::errc::bad_message);
   if (ec)
      return ec;
   return {};
}

void do_test_success(std::string_view input, boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   bool ok = true;

   // ignore_t
   ignore_t value;
   ok &= BOOST_TEST_EQ(do_parse(input, value), error_code());

   // result<ignore_t>
   result<ignore_t> res;
   ok &= BOOST_TEST_EQ(do_parse(input, res), error_code());
   ok &= BOOST_TEST(res.has_value());

   // response<ignore_t>
   response<ignore_t> resp;
   ok &= BOOST_TEST_EQ(do_parse(input, resp), error_code());
   ok &= BOOST_TEST(std::get<0>(resp).has_value());

   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

void do_test_error(
   std::string_view input,
   error_code expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   bool ok = true;

   // ignore_t
   ignore_t value;
   ok &= BOOST_TEST_EQ(do_parse(input, value), expected);

   // result<ignore_t>. The error is reported via the error code,
   // rather than being stored in the result
   result<ignore_t> res;
   ok &= BOOST_TEST_EQ(do_parse(input, res), expected);
   ok &= BOOST_TEST(res.has_value());

   // response<ignore_t>. Same as result<ignore_t>
   response<ignore_t> resp;
   ok &= BOOST_TEST_EQ(do_parse(input, resp), expected);
   ok &= BOOST_TEST(std::get<0>(resp).has_value());

   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

// Any non-error, non-NULL node type is accepted
void test_success_simple()
{
   do_test_success("+abc\r\n"sv);                   // simple string
   do_test_success("+\r\n"sv);                      // empty simple string
   do_test_success("$3\r\nabc\r\n"sv);              // blob string
   do_test_success("$0\r\n\r\n"sv);                 // empty blob string
   do_test_success(":42\r\n"sv);                    // number
   do_test_success(",4.2\r\n"sv);                   // double
   do_test_success("#t\r\n"sv);                     // boolean
   do_test_success("#f\r\n"sv);                     // boolean
   do_test_success("(12345678901234567890\r\n"sv);  // big number
   do_test_success("=7\r\ntxt:abc\r\n"sv);          // verbatim string
}

void test_success_aggregate()
{
   do_test_success("*2\r\n+abc\r\n:42\r\n"sv);  // array
   do_test_success(">2\r\n+abc\r\n:42\r\n"sv);  // push
   do_test_success("~2\r\n+abc\r\n:42\r\n"sv);  // set
   do_test_success("%1\r\n+abc\r\n:42\r\n"sv);  // map
   do_test_success("|1\r\n+abc\r\n:42\r\n"sv);  // attribute

   // Empty aggregates
   do_test_success("*0\r\n"sv);
   do_test_success(">0\r\n"sv);
   do_test_success("~0\r\n"sv);
   do_test_success("%0\r\n"sv);

   // Nested aggregates, with all simple types
   do_test_success(
      "*3\r\n"
      "%2\r\n"
      "+key1\r\n*2\r\n:1\r\n,2.5\r\n"
      "$4\r\nkey2\r\n~2\r\n#t\r\n(123\r\n"
      "=7\r\ntxt:abc\r\n"
      "*0\r\n"sv);
}

// Errors and NULLs at the top level
void test_error_simple()
{
   do_test_error("-ERR something\r\n"sv, error::resp3_simple_error);
   do_test_error("-\r\n"sv, error::resp3_simple_error);
   do_test_error("!3\r\nerr\r\n"sv, error::resp3_blob_error);
   do_test_error("!0\r\n\r\n"sv, error::resp3_blob_error);
   do_test_error("_\r\n"sv, error::resp3_null);
}

// Errors and NULLs nested in aggregates are also reported
void test_error_nested()
{
   // In the different aggregate types
   do_test_error("*2\r\n+abc\r\n-ERR\r\n"sv, error::resp3_simple_error);
   do_test_error(">2\r\n+abc\r\n!3\r\nerr\r\n"sv, error::resp3_blob_error);
   do_test_error("~2\r\n+abc\r\n_\r\n"sv, error::resp3_null);
   do_test_error("|1\r\n+abc\r\n-ERR\r\n"sv, error::resp3_simple_error);

   // As map keys and values
   do_test_error("%1\r\n-ERR\r\n+abc\r\n"sv, error::resp3_simple_error);
   do_test_error("%1\r\n+abc\r\n!3\r\nerr\r\n"sv, error::resp3_blob_error);
   do_test_error("%1\r\n+abc\r\n_\r\n"sv, error::resp3_null);

   // As the first element of an aggregate
   do_test_error("*2\r\n_\r\n+abc\r\n"sv, error::resp3_null);

   // Deeply nested
   do_test_error("*1\r\n*1\r\n*1\r\n-ERR\r\n"sv, error::resp3_simple_error);
   do_test_error("*2\r\n:1\r\n%1\r\n+abc\r\n*2\r\n:1\r\n!3\r\nerr\r\n"sv, error::resp3_blob_error);
   do_test_error("*2\r\n:1\r\n%1\r\n+abc\r\n*2\r\n:1\r\n_\r\n"sv, error::resp3_null);

   // The first error is the one reported
   do_test_error("*2\r\n_\r\n-ERR\r\n"sv, error::resp3_null);
   do_test_error("*2\r\n!3\r\nerr\r\n_\r\n"sv, error::resp3_blob_error);
}

}  // namespace

int main()
{
   test_success_simple();
   test_success_aggregate();
   test_error_simple();
   test_error_nested();

   return boost::report_errors();
}
