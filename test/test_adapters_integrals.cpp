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

template <class T>
void do_test_integrals_success(
   std::string_view input,
   T expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<T> value;
   bool ok = true;
   ok &= BOOST_TEST_EQ(do_parse(input, value), error_code());
   ok &= BOOST_TEST_EQ(value, response<T>{expected});
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

void test_integrals_success()
{
   // Fixed-width types
   // int8_t
   do_test_integrals_success(":42\r\n"sv, std::int8_t(42));
   do_test_integrals_success(":-42\r\n"sv, std::int8_t(-42));
   do_test_integrals_success(":0\r\n"sv, std::int8_t(0));
   do_test_integrals_success(":-128\r\n"sv, (std::numeric_limits<std::int8_t>::min)());
   do_test_integrals_success(":127\r\n"sv, (std::numeric_limits<std::int8_t>::max)());

   // int16_t
   do_test_integrals_success(":1234\r\n"sv, std::int16_t(1234));
   do_test_integrals_success(":-1234\r\n"sv, std::int16_t(-1234));
   do_test_integrals_success(":0\r\n"sv, std::int16_t(0));
   do_test_integrals_success(":-32768\r\n"sv, (std::numeric_limits<std::int16_t>::min)());
   do_test_integrals_success(":32767\r\n"sv, (std::numeric_limits<std::int16_t>::max)());

   // int32_t
   do_test_integrals_success(":123456\r\n"sv, std::int32_t(123456));
   do_test_integrals_success(":-123456\r\n"sv, std::int32_t(-123456));
   do_test_integrals_success(":0\r\n"sv, std::int32_t(0));
   do_test_integrals_success(":-2147483648\r\n"sv, (std::numeric_limits<std::int32_t>::min)());
   do_test_integrals_success(":2147483647\r\n"sv, (std::numeric_limits<std::int32_t>::max)());

   // int64_t
   do_test_integrals_success(":12345678901\r\n"sv, std::int64_t(12345678901));
   do_test_integrals_success(":-12345678901\r\n"sv, std::int64_t(-12345678901));
   do_test_integrals_success(":0\r\n"sv, std::int64_t(0));
   do_test_integrals_success(
      ":-9223372036854775808\r\n"sv,
      (std::numeric_limits<std::int64_t>::min)());
   do_test_integrals_success(
      ":9223372036854775807\r\n"sv,
      (std::numeric_limits<std::int64_t>::max)());

   // uint8_t
   do_test_integrals_success(":42\r\n"sv, std::uint8_t(42));
   do_test_integrals_success(":0\r\n"sv, std::uint8_t(0));
   do_test_integrals_success(":255\r\n"sv, (std::numeric_limits<std::uint8_t>::max)());

   // uint16_t
   do_test_integrals_success(":1234\r\n"sv, std::uint16_t(1234));
   do_test_integrals_success(":0\r\n"sv, std::uint16_t(0));
   do_test_integrals_success(":65535\r\n"sv, (std::numeric_limits<std::uint16_t>::max)());

   // uint32_t
   do_test_integrals_success(":123456\r\n"sv, std::uint32_t(123456));
   do_test_integrals_success(":0\r\n"sv, std::uint32_t(0));
   do_test_integrals_success(":4294967295\r\n"sv, (std::numeric_limits<std::uint32_t>::max)());

   // uint64_t
   do_test_integrals_success(":12345678901\r\n"sv, std::uint64_t(12345678901u));
   do_test_integrals_success(":0\r\n"sv, std::uint64_t(0));
   do_test_integrals_success(
      ":18446744073709551615\r\n"sv,
      (std::numeric_limits<std::uint64_t>::max)());

   // We skip min/max tests because these types don't have a specified width
   // signed char
   do_test_integrals_success(":42\r\n"sv, static_cast<signed char>(42));
   do_test_integrals_success(":-42\r\n"sv, static_cast<signed char>(-42));
   do_test_integrals_success(":0\r\n"sv, static_cast<signed char>(0));

   // unsigned char
   do_test_integrals_success(":42\r\n"sv, static_cast<unsigned char>(42));
   do_test_integrals_success(":0\r\n"sv, static_cast<unsigned char>(0));

   // short
   do_test_integrals_success(":1234\r\n"sv, static_cast<short>(1234));
   do_test_integrals_success(":-1234\r\n"sv, static_cast<short>(-1234));
   do_test_integrals_success(":0\r\n"sv, static_cast<short>(0));

   // unsigned short
   do_test_integrals_success(":1234\r\n"sv, static_cast<unsigned short>(1234));
   do_test_integrals_success(":0\r\n"sv, static_cast<unsigned short>(0));

   // int
   do_test_integrals_success(":1234\r\n"sv, 1234);
   do_test_integrals_success(":-1234\r\n"sv, -1234);
   do_test_integrals_success(":0\r\n"sv, 0);

   // unsigned int
   do_test_integrals_success(":1234\r\n"sv, 1234u);
   do_test_integrals_success(":0\r\n"sv, 0u);

   // long
   do_test_integrals_success(":1234\r\n"sv, 1234l);
   do_test_integrals_success(":-1234\r\n"sv, -1234l);
   do_test_integrals_success(":0\r\n"sv, 0l);

   // unsigned long
   do_test_integrals_success(":1234\r\n"sv, 1234ul);
   do_test_integrals_success(":0\r\n"sv, 0ul);

   // long long
   do_test_integrals_success(":1234\r\n"sv, 1234ll);
   do_test_integrals_success(":-1234\r\n"sv, -1234ll);
   do_test_integrals_success(":0\r\n"sv, 0ll);

   // unsigned long long
   do_test_integrals_success(":1234\r\n"sv, 1234ull);
   do_test_integrals_success(":0\r\n"sv, 0ull);
}

// We allow conversions to integers from other RESP3 types.
// GET returns RESP3 strings, but users store integers there, so this must work.
void test_integrals_other_resp3_types()
{
   do_test_integrals_success("$4\r\n1234\r\n"sv, 1234);  // bulk string
   do_test_integrals_success("(1234\r\n"sv, 1234);       // big number
   do_test_integrals_success("+1234\r\n"sv, 1234);       // simple string
}

template <class T>
void do_test_integrals_error(
   std::string_view input,
   error_code expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<T> value;
   if (!BOOST_TEST_EQ(do_parse(input, value), expected))
      std::cerr << "  Called from " << loc << std::endl;
}

// The original value is a number, but it's out of range
void test_integrals_out_of_range()
{
   // Fixed-width types: max + 1 and min - 1
   // int8_t
   do_test_integrals_error<std::int8_t>(":128\r\n"sv, error::not_a_number);
   do_test_integrals_error<std::int8_t>(":-129\r\n"sv, error::not_a_number);

   // int16_t
   do_test_integrals_error<std::int16_t>(":32768\r\n"sv, error::not_a_number);
   do_test_integrals_error<std::int16_t>(":-32769\r\n"sv, error::not_a_number);

   // int32_t
   do_test_integrals_error<std::int32_t>(":2147483648\r\n"sv, error::not_a_number);
   do_test_integrals_error<std::int32_t>(":-2147483649\r\n"sv, error::not_a_number);

   // int64_t
   do_test_integrals_error<std::int64_t>(":9223372036854775808\r\n"sv, error::not_a_number);
   do_test_integrals_error<std::int64_t>(":-9223372036854775809\r\n"sv, error::not_a_number);

   // uint8_t
   do_test_integrals_error<std::uint8_t>(":256\r\n"sv, error::not_a_number);
   do_test_integrals_error<std::uint8_t>(":-1\r\n"sv, error::not_a_number);

   // uint16_t
   do_test_integrals_error<std::uint16_t>(":65536\r\n"sv, error::not_a_number);
   do_test_integrals_error<std::uint16_t>(":-1\r\n"sv, error::not_a_number);

   // uint32_t
   do_test_integrals_error<std::uint32_t>(":4294967296\r\n"sv, error::not_a_number);
   do_test_integrals_error<std::uint32_t>(":-1\r\n"sv, error::not_a_number);

   // uint64_t
   do_test_integrals_error<std::uint64_t>(":18446744073709551616\r\n"sv, error::not_a_number);
   do_test_integrals_error<std::uint64_t>(":-1\r\n"sv, error::not_a_number);

   // Types with unspecified width: a value that doesn't fit in any integral type
   // (> 2^128) and, for unsigned types, -1

   // signed char
   do_test_integrals_error<signed char>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   do_test_integrals_error<signed char>(
      ":-100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);

   // unsigned char
   do_test_integrals_error<unsigned char>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   do_test_integrals_error<unsigned char>(":-1\r\n"sv, error::not_a_number);

   // short
   do_test_integrals_error<short>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   do_test_integrals_error<short>(
      ":-100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);

   // unsigned short
   do_test_integrals_error<unsigned short>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   do_test_integrals_error<unsigned short>(":-1\r\n"sv, error::not_a_number);

   // int
   do_test_integrals_error<int>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   do_test_integrals_error<int>(
      ":-100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);

   // unsigned int
   do_test_integrals_error<unsigned int>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   do_test_integrals_error<unsigned int>(":-1\r\n"sv, error::not_a_number);

   // long
   do_test_integrals_error<long>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   do_test_integrals_error<long>(
      ":-100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);

   // unsigned long
   do_test_integrals_error<unsigned long>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   do_test_integrals_error<unsigned long>(":-1\r\n"sv, error::not_a_number);

   // long long
   do_test_integrals_error<long long>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   do_test_integrals_error<long long>(
      ":-100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);

   // unsigned long long
   do_test_integrals_error<unsigned long long>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   do_test_integrals_error<unsigned long long>(":-1\r\n"sv, error::not_a_number);
}

// Unrelated RESP3 types cause errors
void test_integrals_unrelated_resp3_types()
{
   // array
   do_test_integrals_error<int>("*1\r\n:42\r\n"sv, error::expects_resp3_simple_type);

   // push
   do_test_integrals_error<int>(">1\r\n:42\r\n"sv, error::expects_resp3_simple_type);

   // set
   do_test_integrals_error<int>("~1\r\n:42\r\n"sv, error::expects_resp3_simple_type);

   // map
   do_test_integrals_error<int>("%1\r\n:42\r\n:43\r\n"sv, error::expects_resp3_simple_type);

   // attribute
   do_test_integrals_error<int>("|1\r\n:42\r\n:43\r\n"sv, error::expects_resp3_simple_type);

   // doublean
   do_test_integrals_error<int>(",1.5\r\n"sv, error::not_a_number);
   do_test_integrals_error<int>(",inf\r\n"sv, error::not_a_number);
   // TODO: this should likely fail. We should look at the type in the node.
   // do_test_integrals_error<int>(",1\r\n"sv, error::not_a_number);

   // boolean
   do_test_integrals_error<int>("#t\r\n"sv, error::not_a_number);
   do_test_integrals_error<int>("#f\r\n"sv, error::not_a_number);

   // verbatim string
   do_test_integrals_error<int>("=8\r\ntxt:1234\r\n"sv, error::not_a_number);
}

// A node with type number but containing rubbish yields an error.
// The parser can't fully validate the number, so these tests add value.
void test_bad_number()
{
   do_test_integrals_error<int>(":\r\n"sv, error::empty_field);
   do_test_integrals_error<int>(":0xabdc\r\n"sv, error::not_a_number);
   do_test_integrals_error<int>(":gibberish\r\n"sv, error::not_a_number);
   do_test_integrals_error<int>(":\0\r\n"sv, error::not_a_number);
}

}  // namespace

int main()
{
   // Simple adapters
   test_integrals_success();
   test_integrals_other_resp3_types();

   test_integrals_out_of_range();
   test_integrals_unrelated_resp3_types();
   test_bad_number();

   return boost::report_errors();
}
