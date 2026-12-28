//
// Copyright (c) 2026 Marcelo Zimbres Silva (mzimbres@gmail.com),
// Ruben Perez Hidalgo (rubenperez038 at gmail dot com)
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

#include <boost/redis/adapter/adapt.hpp>
#include <boost/redis/error.hpp>
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/response.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/system/error_code.hpp>

#include "adapter_utils.hpp"
#include "std_operators.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <string_view>
#include <system_error>

using namespace boost::redis;
using namespace std::literals;
using boost::system::error_code;
using boost::redis::test::do_parse;
using boost::redis::test::check_parse_error;
using boost::redis::test::parse_and_check;

namespace {

void test_success()
{
   // Regular values
   parse_and_check(",4.2\r\n"sv, 4.2);
   parse_and_check(",-4.2\r\n"sv, -4.2);
   parse_and_check(",42\r\n"sv, 42.0);
   parse_and_check(",-42\r\n"sv, -42.0);

   // The RESP3 spec allows an explicit leading '+'
   // TODO: fix this bug
   // parse_and_check(",+4.2\r\n"sv, 4.2);
   // parse_and_check(",+1.5e10\r\n"sv, 1.5e10);

   // Zero
   // TODO: the strtod-based implementation used with libc++ rejects zeros
#ifndef _LIBCPP_VERSION
   parse_and_check(",0\r\n"sv, 0.0);
   parse_and_check(",0.0\r\n"sv, 0.0);
   parse_and_check(",-0\r\n"sv, 0.0);
   parse_and_check(",-0.0\r\n"sv, 0.0);
#endif

   // Exponential
   parse_and_check(",1.5e10\r\n"sv, 1.5e10);
   parse_and_check(",1.5E10\r\n"sv, 1.5e10);
   parse_and_check(",1.5e+10\r\n"sv, 1.5e10);
   parse_and_check(",-1.5e10\r\n"sv, -1.5e10);

   // Exponential, negative exponent
   parse_and_check(",1.5e-10\r\n"sv, 1.5e-10);
   parse_and_check(",1.5E-10\r\n"sv, 1.5e-10);
   parse_and_check(",-1.5e-10\r\n"sv, -1.5e-10);

   // Limits
   parse_and_check(",2.2250738585072014e-308\r\n"sv, (std::numeric_limits<double>::min)());
   parse_and_check(",1.7976931348623157e+308\r\n"sv, (std::numeric_limits<double>::max)());
   parse_and_check(",-1.7976931348623157e+308\r\n"sv, std::numeric_limits<double>::lowest());

   // Denormals
   parse_and_check(",4.9406564584124654e-324\r\n"sv, std::numeric_limits<double>::denorm_min());
   parse_and_check(",-4.9406564584124654e-324\r\n"sv, -std::numeric_limits<double>::denorm_min());
   parse_and_check(",1e-310\r\n"sv, 1e-310);

   // Infinity. This is how Redis serializes infinities
   // TODO: the strtod-based implementation used with libc++ rejects positive infinity
#ifndef _LIBCPP_VERSION
   parse_and_check(",inf\r\n"sv, std::numeric_limits<double>::infinity());
#endif
   parse_and_check(",-inf\r\n"sv, -std::numeric_limits<double>::infinity());
}

void test_nan()
{
   // NaN. NaN != NaN, so we can't use parse_and_check
   response<double> value;
   BOOST_TEST_EQ(do_parse(",nan\r\n", value), error_code());
   BOOST_TEST(std::isnan(std::get<0>(value).value_or(0.0)));
}

// We allow conversions to floats from other RESP3 types.
// GET returns RESP3 strings, but users store floats there, so this must work.
void test_other_resp3_types()
{
   parse_and_check("$3\r\n4.2\r\n"sv, 4.2);  // bulk string
   parse_and_check("+4.2\r\n"sv, 4.2);       // simple string
   // TODO: should streamed strings work?
}

// Unrelated RESP3 types cause errors
void test_unrelated_resp3_types()
{
   // array
   check_parse_error<double>("*1\r\n,4.2\r\n"sv, error::expects_resp3_simple_type);

   // push
   check_parse_error<double>(">1\r\n,4.2\r\n"sv, error::expects_resp3_simple_type);

   // set
   check_parse_error<double>("~1\r\n,4.2\r\n"sv, error::expects_resp3_simple_type);

   // map
   check_parse_error<double>("%1\r\n,4.2\r\n,4.3\r\n"sv, error::expects_resp3_simple_type);

   // attribute
   check_parse_error<double>("|1\r\n,4.2\r\n,4.3\r\n"sv, error::expects_resp3_simple_type);

   // number
   // TODO: this should likely fail. We should look at the type in the node.
   // check_parse_error<double>(":42\r\n"sv, error::not_a_double);

   // big number
   // TODO: this should likely fail. We should look at the type in the node.
   // check_parse_error<double>("(1234\r\n"sv, error::not_a_double);

   // boolean
   check_parse_error<double>("#t\r\n"sv, error::not_a_double);
   check_parse_error<double>("#f\r\n"sv, error::not_a_double);

   // verbatim string
   check_parse_error<double>("=7\r\ntxt:4.2\r\n"sv, error::not_a_double);
}

// A node with type number but containing rubbish yields an error.
// The parser can't fully validate the number, so these tests add value.
void test_bad_double()
{
   check_parse_error<double>(",1.2e999\r\n"sv, error::not_a_double);
   check_parse_error<double>(",\r\n"sv, error::empty_field);
   check_parse_error<double>(",gibberish\r\n"sv, error::not_a_double);
   // TODO: the strtod-based implementation used with libc++ accepts these
#ifndef _LIBCPP_VERSION
   check_parse_error<double>(",0xabdc\r\n"sv, error::not_a_double);
   check_parse_error<double>(",4.2trailing_chars\r\n"sv, error::not_a_double);
#endif
   check_parse_error<double>(",\0\r\n"sv, error::not_a_double);
   check_parse_error<double>(",++4.2\r\n"sv, error::not_a_double);
   check_parse_error<double>(",+-4.2\r\n"sv, error::not_a_double);
   check_parse_error<double>("$0\r\n\r\n"sv, error::not_a_double);
}

}  // namespace

int main()
{
   test_success();
   test_nan();
   test_other_resp3_types();

   test_unrelated_resp3_types();
   test_bad_double();

   return boost::report_errors();
}
