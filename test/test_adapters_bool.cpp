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

#include <iostream>
#include <string_view>
#include <system_error>

using namespace boost::redis;
using namespace std::literals;
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::system::error_code;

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

void do_test_success(
   std::string_view input,
   bool expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<bool> value;
   bool ok = true;
   ok &= BOOST_TEST_EQ(do_parse(input, value), error_code());
   ok &= BOOST_TEST_EQ(value, response<bool>{expected});
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

void test_success()
{
   do_test_success("#t\r\n"sv, true);
   do_test_success("#f\r\n"sv, false);
}

void do_test_error(
   std::string_view input,
   error_code expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<bool> value;
   if (!BOOST_TEST_EQ(do_parse(input, value), expected))
      std::cerr << "  Called from " << loc << std::endl;
}

// Unrelated RESP3 types cause errors
void test_unrelated_resp3_types()
{
   // array
   do_test_error("*1\r\n#t\r\n"sv, error::expects_resp3_simple_type);

   // push
   do_test_error(">1\r\n#t\r\n"sv, error::expects_resp3_simple_type);

   // set
   do_test_error("~1\r\n#t\r\n"sv, error::expects_resp3_simple_type);

   // map
   do_test_error("%1\r\n#t\r\n#f\r\n"sv, error::expects_resp3_simple_type);

   // attribute
   do_test_error("|1\r\n#t\r\n#f\r\n"sv, error::expects_resp3_simple_type);

   // TODO: simple types other than boolean should fail, but are converted
   // by looking only at the first character. We should look at the type in the node.
   // Note that ":1" currently yields false.
   // Should numbers be accepted? Many commands return :1/:0 for booleans
   // (e.g. SISMEMBER, EXISTS), even in RESP3.

   // // simple string
   // do_test_error("+t\r\n"sv, error::unexpected_bool_value);

   // // blob string
   // do_test_error("$1\r\nt\r\n"sv, error::unexpected_bool_value);

   // // verbatim string
   // do_test_error("=5\r\ntxt:t\r\n"sv, error::unexpected_bool_value);

   // // number
   // do_test_error(":1\r\n"sv, error::unexpected_bool_value);

   // // double
   // do_test_error(",1.0\r\n"sv, error::unexpected_bool_value);

   // // big number
   // do_test_error("(1\r\n"sv, error::unexpected_bool_value);
}

// A node with type boolean but containing rubbish yields an error.
// The parser only validates the first character, so these tests add value.
void test_bad_bool()
{
   do_test_error("#\r\n"sv, error::empty_field);
   do_test_error("#x\r\n"sv, error::unexpected_bool_value);
   do_test_error("#T\r\n"sv, error::unexpected_bool_value);
   do_test_error("#1\r\n"sv, error::unexpected_bool_value);

   // TODO: only the first character is checked, so these are accepted
   // do_test_error("#true\r\n"sv, error::unexpected_bool_value);
   // do_test_error("#ff\r\n"sv, error::unexpected_bool_value);
   // do_test_error("#t\0\r\n"sv, error::unexpected_bool_value);
}

}  // namespace

int main()
{
   test_success();

   test_unrelated_resp3_types();
   test_bad_bool();

   return boost::report_errors();
}
