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

#include <cstdint>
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

void test_success()
{
   do_test_success(",4.2\r\n"sv, 4.2);
   // TODO: cover zero, negative zero, exponential, exponential negative, min, max, denorm, inf, -inf, nan, -nan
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

// The original value is a number, but it's out of range
void test_out_of_range()
{
   // TODO: is this OK?
   do_test_error(",1.2e999\r\n"sv, error::not_a_double);
}

// Unrelated RESP3 types cause errors
void test_unrelated_resp3_types()
{
   // TODO: these types
   // array
   // push
   // set
   // map
   // attribute
   // number
   // big number
   // boolean
   // verbatim string
}

// A node with type number but containing rubbish yields an error.
// The parser can't fully validate the number, so these tests add value.
void test_bad_double()
{
   do_test_error(",\r\n"sv, error::empty_field);
   do_test_error(",0xabdc\r\n"sv, error::not_a_double);
   do_test_error(",gibberish\r\n"sv, error::not_a_double);
   do_test_error(",4.2trailing_chars\r\n"sv, error::not_a_double);
   do_test_error(",\0\r\n"sv, error::not_a_double);
}

}  // namespace

int main()
{
   // Simple adapters
   test_success();
   test_other_resp3_types();

   test_out_of_range();
   test_unrelated_resp3_types();
   test_bad_double();

   return boost::report_errors();
}
