//
// Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com),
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

#include <iostream>
#include <optional>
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
   parse_and_check("#t\r\n"sv, true);
   parse_and_check("#f\r\n"sv, false);
}

void test_other_resp3_types()
{
   check_parse_error<bool>("+t\r\n"sv, error::unexpected_bool_value);
   check_parse_error<bool>("+f\r\n"sv, error::unexpected_bool_value);

   check_parse_error<bool>("$1\r\nt\r\n"sv, error::unexpected_bool_value);
   check_parse_error<bool>("$1\r\nf\r\n"sv, error::unexpected_bool_value);

   check_parse_error<bool>("+true\r\n"sv, error::unexpected_bool_value);
   check_parse_error<bool>("+false\r\n"sv, error::unexpected_bool_value);

   // TODO: should streamed strings work?
}

// Unrelated RESP3 types cause errors
void test_unrelated_resp3_types()
{
   // array
   check_parse_error<bool>("*1\r\n#t\r\n"sv, error::expects_resp3_simple_type);

   // push
   check_parse_error<bool>(">1\r\n#t\r\n"sv, error::expects_resp3_simple_type);

   // set
   check_parse_error<bool>("~1\r\n#t\r\n"sv, error::expects_resp3_simple_type);

   // map
   check_parse_error<bool>("%1\r\n#t\r\n#f\r\n"sv, error::expects_resp3_simple_type);

   // attribute
   check_parse_error<bool>("|1\r\n#t\r\n#f\r\n"sv, error::expects_resp3_simple_type);

   // verbatim string
   check_parse_error<bool>("=5\r\ntxt:t\r\n"sv, error::unexpected_bool_value);

   // number
   check_parse_error<bool>(":1\r\n"sv, error::unexpected_bool_value);

   // double
   check_parse_error<bool>(",1.0\r\n"sv, error::unexpected_bool_value);

   // big number
   check_parse_error<bool>("(1\r\n"sv, error::unexpected_bool_value);
}

// A node with type boolean but containing rubbish yields an error.
// The parser only validates the first character, so these tests add value.
void test_bad_bool()
{
   check_parse_error<bool>("#\r\n"sv, error::empty_field);
   check_parse_error<bool>("#x\r\n"sv, error::unexpected_bool_value);
   check_parse_error<bool>("#T\r\n"sv, error::unexpected_bool_value);
   check_parse_error<bool>("#1\r\n"sv, error::unexpected_bool_value);

   check_parse_error<bool>("#true\r\n"sv, error::unexpected_bool_value);
   check_parse_error<bool>("#ff\r\n"sv, error::unexpected_bool_value);
   check_parse_error<bool>("#t\0\r\n"sv, error::unexpected_bool_value);

   check_parse_error<bool>("$0\r\n\r\n"sv, error::unexpected_bool_value);
   check_parse_error<bool>("$?\r\n;0\r\n"sv, error::unexpected_bool_value);
   check_parse_error<std::optional<bool>>("$?\r\n;0\r\n"sv, error::unexpected_bool_value);
}

}  // namespace

int main()
{
   test_success();
   test_other_resp3_types();

   test_unrelated_resp3_types();
   test_bad_bool();

   return boost::report_errors();
}
