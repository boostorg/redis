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
#include <boost/redis/resp3/type.hpp>
#include <boost/redis/response.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/system/error_code.hpp>

#include "adapter_utils.hpp"
#include "std_operators.hpp"

#include <iostream>
#include <string>
#include <string_view>
#include <system_error>

using namespace boost::redis;
using namespace std::literals;
using boost::redis::test::custom_error;
using boost::redis::test::custom_value;
using boost::redis::test::check_parse_error;
using boost::redis::test::parse_and_check;

// User-defined types can be used with the adapters by defining
// boost_redis_from_bulk, found via ADL.

// custom_value (defined in adapter_utils.hpp) records the node
// it was parsed from, and fails with custom_error if the value is "error"

namespace {

// boost_redis_from_bulk is called with the node, for any simple type
void test_success()
{
   using resp3::type;

   parse_and_check<custom_value>("+abc\r\n"sv, {type::simple_string, "abc"});
   parse_and_check<custom_value>("$3\r\nabc\r\n"sv, {type::blob_string, "abc"});
   parse_and_check<custom_value>("$0\r\n\r\n"sv, {type::blob_string, ""});
   parse_and_check<custom_value>(":42\r\n"sv, {type::number, "42"});
   parse_and_check<custom_value>(",4.2\r\n"sv, {type::doublean, "4.2"});
   parse_and_check<custom_value>("#t\r\n"sv, {type::boolean, "t"});
   parse_and_check<custom_value>(
      "(12345678901234567890\r\n"sv,
      {type::big_number, "12345678901234567890"});
   parse_and_check<custom_value>("=7\r\ntxt:abc\r\n"sv, {type::verbatim_string, "txt:abc"});
   // TODO: should streamed strings work?
}

// Errors reported by boost_redis_from_bulk are propagated
void test_error()
{
   check_parse_error<custom_value>("+error\r\n"sv, custom_error);
   check_parse_error<custom_value>("$5\r\nerror\r\n"sv, custom_error);
}

// Aggregate types are rejected before calling boost_redis_from_bulk
void test_incompatible_types()
{
   // array
   check_parse_error<custom_value>("*1\r\n+abc\r\n"sv, error::expects_resp3_simple_type);

   // push
   check_parse_error<custom_value>(">1\r\n+abc\r\n"sv, error::expects_resp3_simple_type);

   // set
   check_parse_error<custom_value>("~1\r\n+abc\r\n"sv, error::expects_resp3_simple_type);

   // map
   check_parse_error<custom_value>("%1\r\n+abc\r\n+def\r\n"sv, error::expects_resp3_simple_type);

   // attribute
   check_parse_error<custom_value>("|1\r\n+abc\r\n+def\r\n"sv, error::expects_resp3_simple_type);
}

}  // namespace

int main()
{
   test_success();
   test_error();
   test_incompatible_types();

   return boost::report_errors();
}
