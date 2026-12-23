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
   double expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<double> value;
   bool ok = true;
   ok &= BOOST_TEST_EQ(do_parse(input, value), error_code());
   ok &= BOOST_TEST_EQ(value, response<double>{expected});
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

// Parses input, checking for success, and returns the resulting double.
// Required for values that can't be checked using operator== (like NaN or -0.0)
double do_parse_double(std::string_view input, boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<double> value;
   bool ok = BOOST_TEST_EQ(do_parse(input, value), error_code());
   ok = ok && BOOST_TEST(std::get<0>(value).has_value());
   if (!ok) {
      std::cerr << "  Called from " << loc << std::endl;
      return 0.0;
   }
   return std::get<0>(value).value();
}

void test_success()
{
   // Regular values
   do_test_success(",4.2\r\n"sv, 4.2);
   do_test_success(",-4.2\r\n"sv, -4.2);
   do_test_success(",42\r\n"sv, 42.0);
   do_test_success(",-42\r\n"sv, -42.0);

   // The RESP3 spec allows an explicit leading '+'
   do_test_success(",+4.2\r\n"sv, 4.2);
   do_test_success(",+1.5e10\r\n"sv, 1.5e10);

   // Zero
   do_test_success(",0\r\n"sv, 0.0);
   do_test_success(",0.0\r\n"sv, 0.0);

   // Negative zero. operator== doesn't distinguish between 0.0 and -0.0
   BOOST_TEST(std::signbit(do_parse_double(",-0\r\n"sv)));
   BOOST_TEST(std::signbit(do_parse_double(",-0.0\r\n"sv)));

   // Exponential
   do_test_success(",1.5e10\r\n"sv, 1.5e10);
   do_test_success(",1.5E10\r\n"sv, 1.5e10);
   do_test_success(",1.5e+10\r\n"sv, 1.5e10);
   do_test_success(",-1.5e10\r\n"sv, -1.5e10);

   // Exponential, negative exponent
   do_test_success(",1.5e-10\r\n"sv, 1.5e-10);
   do_test_success(",1.5E-10\r\n"sv, 1.5e-10);
   do_test_success(",-1.5e-10\r\n"sv, -1.5e-10);

   // Limits
   do_test_success(",2.2250738585072014e-308\r\n"sv, (std::numeric_limits<double>::min)());
   do_test_success(",1.7976931348623157e+308\r\n"sv, (std::numeric_limits<double>::max)());
   do_test_success(",-1.7976931348623157e+308\r\n"sv, std::numeric_limits<double>::lowest());

   // Denormals
   do_test_success(",4.9406564584124654e-324\r\n"sv, std::numeric_limits<double>::denorm_min());
   do_test_success(",-4.9406564584124654e-324\r\n"sv, -std::numeric_limits<double>::denorm_min());
   do_test_success(",1e-310\r\n"sv, 1e-310);

   // Infinity. This is how Redis serializes infinities
   do_test_success(",inf\r\n"sv, std::numeric_limits<double>::infinity());
   do_test_success(",-inf\r\n"sv, -std::numeric_limits<double>::infinity());

   // NaN. NaN != NaN, so we can't use do_test_success
   BOOST_TEST(std::isnan(do_parse_double(",nan\r\n"sv)));
   BOOST_TEST(std::isnan(do_parse_double(",-nan\r\n"sv)));
}

// We allow conversions to floats from other RESP3 types.
// GET returns RESP3 strings, but users store floats there, so this must work.
void test_other_resp3_types()
{
   do_test_success("$3\r\n4.2\r\n"sv, 4.2);  // bulk string
   do_test_success("+4.2\r\n"sv, 4.2);       // simple string
}

void do_test_error(
   std::string_view input,
   error_code expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<double> value;
   if (!BOOST_TEST_EQ(do_parse(input, value), expected))
      std::cerr << "  Called from " << loc << std::endl;
}

// Unrelated RESP3 types cause errors
void test_unrelated_resp3_types()
{
   // array
   do_test_error("*1\r\n,4.2\r\n"sv, error::expects_resp3_simple_type);

   // push
   do_test_error(">1\r\n,4.2\r\n"sv, error::expects_resp3_simple_type);

   // set
   do_test_error("~1\r\n,4.2\r\n"sv, error::expects_resp3_simple_type);

   // map
   do_test_error("%1\r\n,4.2\r\n,4.3\r\n"sv, error::expects_resp3_simple_type);

   // attribute
   do_test_error("|1\r\n,4.2\r\n,4.3\r\n"sv, error::expects_resp3_simple_type);

   // number
   // TODO: this should likely fail. We should look at the type in the node.
   // do_test_error(":42\r\n"sv, error::not_a_double);

   // big number
   // TODO: this should likely fail. We should look at the type in the node.
   // do_test_error("(1234\r\n"sv, error::not_a_double);

   // boolean
   do_test_error("#t\r\n"sv, error::not_a_double);
   do_test_error("#f\r\n"sv, error::not_a_double);

   // verbatim string
   do_test_error("=7\r\ntxt:4.2\r\n"sv, error::not_a_double);
}

// A node with type number but containing rubbish yields an error.
// The parser can't fully validate the number, so these tests add value.
void test_bad_double()
{
   do_test_error(",1.2e999\r\n"sv, error::not_a_double);
   do_test_error(",\r\n"sv, error::empty_field);
   do_test_error(",0xabdc\r\n"sv, error::not_a_double);
   do_test_error(",gibberish\r\n"sv, error::not_a_double);
   do_test_error(",4.2trailing_chars\r\n"sv, error::not_a_double);
   do_test_error(",\0\r\n"sv, error::not_a_double);
   do_test_error(",++4.2\r\n"sv, error::not_a_double);
   do_test_error(",+-4.2\r\n"sv, error::not_a_double);
}

}  // namespace

int main()
{
   // Simple adapters
   test_success();
   test_other_resp3_types();

   test_unrelated_resp3_types();
   test_bad_double();

   return boost::report_errors();
}
