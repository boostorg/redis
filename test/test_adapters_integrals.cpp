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
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/response.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/system/error_code.hpp>

#include "adapter_utils.hpp"
#include "std_operators.hpp"

#include <cstdint>
#include <iostream>
#include <limits>
#include <string_view>
#include <system_error>

using namespace boost::redis;
using namespace std::literals;
using boost::system::error_code;
using boost::redis::test::check_parse_error;
using boost::redis::test::parse_and_check;

namespace {

void test_success()
{
   // Fixed-width types
   // int8_t
   parse_and_check(":42\r\n"sv, std::int8_t(42));
   parse_and_check(":-42\r\n"sv, std::int8_t(-42));
   parse_and_check(":0\r\n"sv, std::int8_t(0));
   parse_and_check(":-128\r\n"sv, (std::numeric_limits<std::int8_t>::min)());
   parse_and_check(":127\r\n"sv, (std::numeric_limits<std::int8_t>::max)());

   // int16_t
   parse_and_check(":1234\r\n"sv, std::int16_t(1234));
   parse_and_check(":-1234\r\n"sv, std::int16_t(-1234));
   parse_and_check(":0\r\n"sv, std::int16_t(0));
   parse_and_check(":-32768\r\n"sv, (std::numeric_limits<std::int16_t>::min)());
   parse_and_check(":32767\r\n"sv, (std::numeric_limits<std::int16_t>::max)());

   // int32_t
   parse_and_check(":123456\r\n"sv, std::int32_t(123456));
   parse_and_check(":-123456\r\n"sv, std::int32_t(-123456));
   parse_and_check(":0\r\n"sv, std::int32_t(0));
   parse_and_check(":-2147483648\r\n"sv, (std::numeric_limits<std::int32_t>::min)());
   parse_and_check(":2147483647\r\n"sv, (std::numeric_limits<std::int32_t>::max)());

   // int64_t
   parse_and_check(":12345678901\r\n"sv, std::int64_t(12345678901));
   parse_and_check(":-12345678901\r\n"sv, std::int64_t(-12345678901));
   parse_and_check(":0\r\n"sv, std::int64_t(0));
   parse_and_check(":-9223372036854775808\r\n"sv, (std::numeric_limits<std::int64_t>::min)());
   parse_and_check(":9223372036854775807\r\n"sv, (std::numeric_limits<std::int64_t>::max)());

   // uint8_t
   parse_and_check(":42\r\n"sv, std::uint8_t(42));
   parse_and_check(":0\r\n"sv, std::uint8_t(0));
   parse_and_check(":255\r\n"sv, (std::numeric_limits<std::uint8_t>::max)());

   // uint16_t
   parse_and_check(":1234\r\n"sv, std::uint16_t(1234));
   parse_and_check(":0\r\n"sv, std::uint16_t(0));
   parse_and_check(":65535\r\n"sv, (std::numeric_limits<std::uint16_t>::max)());

   // uint32_t
   parse_and_check(":123456\r\n"sv, std::uint32_t(123456));
   parse_and_check(":0\r\n"sv, std::uint32_t(0));
   parse_and_check(":4294967295\r\n"sv, (std::numeric_limits<std::uint32_t>::max)());

   // uint64_t
   parse_and_check(":12345678901\r\n"sv, std::uint64_t(12345678901u));
   parse_and_check(":0\r\n"sv, std::uint64_t(0));
   parse_and_check(":18446744073709551615\r\n"sv, (std::numeric_limits<std::uint64_t>::max)());

   // We skip min/max tests because these types don't have a specified width
   // signed char
   parse_and_check(":42\r\n"sv, static_cast<signed char>(42));
   parse_and_check(":-42\r\n"sv, static_cast<signed char>(-42));
   parse_and_check(":0\r\n"sv, static_cast<signed char>(0));

   // unsigned char
   parse_and_check(":42\r\n"sv, static_cast<unsigned char>(42));
   parse_and_check(":0\r\n"sv, static_cast<unsigned char>(0));

   // short
   parse_and_check(":1234\r\n"sv, static_cast<short>(1234));
   parse_and_check(":-1234\r\n"sv, static_cast<short>(-1234));
   parse_and_check(":0\r\n"sv, static_cast<short>(0));

   // unsigned short
   parse_and_check(":1234\r\n"sv, static_cast<unsigned short>(1234));
   parse_and_check(":0\r\n"sv, static_cast<unsigned short>(0));

   // int
   parse_and_check(":1234\r\n"sv, 1234);
   parse_and_check(":-1234\r\n"sv, -1234);
   parse_and_check(":0\r\n"sv, 0);

   // unsigned int
   parse_and_check(":1234\r\n"sv, 1234u);
   parse_and_check(":0\r\n"sv, 0u);

   // long
   parse_and_check(":1234\r\n"sv, 1234l);
   parse_and_check(":-1234\r\n"sv, -1234l);
   parse_and_check(":0\r\n"sv, 0l);

   // unsigned long
   parse_and_check(":1234\r\n"sv, 1234ul);
   parse_and_check(":0\r\n"sv, 0ul);

   // long long
   parse_and_check(":1234\r\n"sv, 1234ll);
   parse_and_check(":-1234\r\n"sv, -1234ll);
   parse_and_check(":0\r\n"sv, 0ll);

   // unsigned long long
   parse_and_check(":1234\r\n"sv, 1234ull);
   parse_and_check(":0\r\n"sv, 0ull);

   // The RESP3 spec allows an explicit leading '+'
   // TODO: fix this bug
   // parse_and_check(":+42\r\n"sv, 42);
   // parse_and_check(":+42\r\n"sv, 42u);
}

// We allow conversions to integers from other RESP3 types.
// GET returns RESP3 strings, but users store integers there, so this must work.
void test_other_resp3_types()
{
   parse_and_check("$4\r\n1234\r\n"sv, 1234);  // bulk string
   parse_and_check("(1234\r\n"sv, 1234);       // big number
   parse_and_check("+1234\r\n"sv, 1234);       // simple string
   // TODO: should streamed strings work?
}

// The original value is a number, but it's out of range
void test_out_of_range()
{
   // Fixed-width types: max + 1 and min - 1
   // int8_t
   check_parse_error<std::int8_t>(":128\r\n"sv, error::not_a_number);
   check_parse_error<std::int8_t>(":-129\r\n"sv, error::not_a_number);

   // int16_t
   check_parse_error<std::int16_t>(":32768\r\n"sv, error::not_a_number);
   check_parse_error<std::int16_t>(":-32769\r\n"sv, error::not_a_number);

   // int32_t
   check_parse_error<std::int32_t>(":2147483648\r\n"sv, error::not_a_number);
   check_parse_error<std::int32_t>(":-2147483649\r\n"sv, error::not_a_number);

   // int64_t
   check_parse_error<std::int64_t>(":9223372036854775808\r\n"sv, error::not_a_number);
   check_parse_error<std::int64_t>(":-9223372036854775809\r\n"sv, error::not_a_number);

   // uint8_t
   check_parse_error<std::uint8_t>(":256\r\n"sv, error::not_a_number);
   check_parse_error<std::uint8_t>(":-1\r\n"sv, error::not_a_number);

   // uint16_t
   check_parse_error<std::uint16_t>(":65536\r\n"sv, error::not_a_number);
   check_parse_error<std::uint16_t>(":-1\r\n"sv, error::not_a_number);

   // uint32_t
   check_parse_error<std::uint32_t>(":4294967296\r\n"sv, error::not_a_number);
   check_parse_error<std::uint32_t>(":-1\r\n"sv, error::not_a_number);

   // uint64_t
   check_parse_error<std::uint64_t>(":18446744073709551616\r\n"sv, error::not_a_number);
   check_parse_error<std::uint64_t>(":-1\r\n"sv, error::not_a_number);

   // Types with unspecified width: a value that doesn't fit in any integral type
   // (> 2^128) and, for unsigned types, -1

   // signed char
   check_parse_error<signed char>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   check_parse_error<signed char>(
      ":-100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);

   // unsigned char
   check_parse_error<unsigned char>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   check_parse_error<unsigned char>(":-1\r\n"sv, error::not_a_number);

   // short
   check_parse_error<short>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   check_parse_error<short>(
      ":-100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);

   // unsigned short
   check_parse_error<unsigned short>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   check_parse_error<unsigned short>(":-1\r\n"sv, error::not_a_number);

   // int
   check_parse_error<int>(":100000000000000000000000000000000000000000\r\n"sv, error::not_a_number);
   check_parse_error<int>(
      ":-100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);

   // unsigned int
   check_parse_error<unsigned int>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   check_parse_error<unsigned int>(":-1\r\n"sv, error::not_a_number);

   // long
   check_parse_error<long>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   check_parse_error<long>(
      ":-100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);

   // unsigned long
   check_parse_error<unsigned long>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   check_parse_error<unsigned long>(":-1\r\n"sv, error::not_a_number);

   // long long
   check_parse_error<long long>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   check_parse_error<long long>(
      ":-100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);

   // unsigned long long
   check_parse_error<unsigned long long>(
      ":100000000000000000000000000000000000000000\r\n"sv,
      error::not_a_number);
   check_parse_error<unsigned long long>(":-1\r\n"sv, error::not_a_number);
}

// Unrelated RESP3 types cause errors
void test_unrelated_resp3_types()
{
   // array
   check_parse_error<int>("*1\r\n:42\r\n"sv, error::expects_resp3_simple_type);

   // push
   check_parse_error<int>(">1\r\n:42\r\n"sv, error::expects_resp3_simple_type);

   // set
   check_parse_error<int>("~1\r\n:42\r\n"sv, error::expects_resp3_simple_type);

   // map
   check_parse_error<int>("%1\r\n:42\r\n:43\r\n"sv, error::expects_resp3_simple_type);

   // attribute
   check_parse_error<int>("|1\r\n:42\r\n:43\r\n"sv, error::expects_resp3_simple_type);

   // doublean
   check_parse_error<int>(",1.5\r\n"sv, error::not_a_number);
   check_parse_error<int>(",inf\r\n"sv, error::not_a_number);
   // TODO: this should likely fail. We should look at the type in the node.
   // do_test_integrals_error<int>(",1\r\n"sv, error::not_a_number);

   // boolean
   check_parse_error<int>("#t\r\n"sv, error::not_a_number);
   check_parse_error<int>("#f\r\n"sv, error::not_a_number);

   // verbatim string
   check_parse_error<int>("=8\r\ntxt:1234\r\n"sv, error::not_a_number);
}

// A node with type number but containing rubbish yields an error.
// The parser can't fully validate the number, so these tests add value.
void test_bad_number()
{
   check_parse_error<int>(":\r\n"sv, error::empty_field);
   check_parse_error<int>(":0xabdc\r\n"sv, error::not_a_number);
   check_parse_error<int>(":gibberish\r\n"sv, error::not_a_number);
   check_parse_error<int>(":42trailing_chars\r\n"sv, error::not_a_number);
   check_parse_error<int>(":\0\r\n"sv, error::not_a_number);
   check_parse_error<int>(":++42\r\n"sv, error::not_a_number);
   check_parse_error<int>(":+-42\r\n"sv, error::not_a_number);
   check_parse_error<int>("$0\r\n\r\n"sv, error::not_a_number);
   check_parse_error<int>(
      "$?\r\n;4\r\nHell\r\n;5\r\no wor\r\n;1\r\nd\r\n;0\r\n"sv,
      error::not_a_number);
}

}  // namespace

int main()
{
   test_success();
   test_other_resp3_types();

   test_out_of_range();
   test_unrelated_resp3_types();
   test_bad_number();

   return boost::report_errors();
}
