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

// resp3 types:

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

template <class T>
void do_test_success(
   std::string_view input,
   T expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<T> value;
   bool ok = true;
   ok &= BOOST_TEST_EQ(do_parse(input, value), error_code());
   ok &= BOOST_TEST_EQ(value, response<T>{std::move(expected)});
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

void test_success()
{
   // clang-format off
   
   // Regular values
   do_test_success(
      "%1\r\n:123\r\n:456\r\n"sv,
      std::map<int, int>{{123, 456}}
   );
   // TODO: extract all cases from test_adapters.cpp
   do_test_success(
      "%1\r\n:123\r\n:456\r\n"sv,
      std::map<int, std::optional<int>>{{123, 456}}
   );

   // Custom allocator/comparison functions/hash
   // Attribute type
   // Empty values

   // clang-format on
}

// void do_test_error(
//    std::string_view input,
//    error_code expected,
//    boost::source_location loc = BOOST_CURRENT_LOCATION)
// {
//    response<double> value;
//    if (!BOOST_TEST_EQ(do_parse(input, value), expected))
//       std::cerr << "  Called from " << loc << std::endl;
// }

// Error tests:
//   key parsing fails (e.g. unrelated type)
//   value parsing fails (e.g. unrelated type)
//   unrelated type: fill this

// // Unrelated RESP3 types cause errors
// void test_unrelated_resp3_types()
// {
//    // array
//    do_test_error("*1\r\n,4.2\r\n"sv, error::expects_resp3_simple_type);

//    // push
//    do_test_error(">1\r\n,4.2\r\n"sv, error::expects_resp3_simple_type);

//    // set
//    do_test_error("~1\r\n,4.2\r\n"sv, error::expects_resp3_simple_type);

//    // map
//    do_test_error("%1\r\n,4.2\r\n,4.3\r\n"sv, error::expects_resp3_simple_type);

//    // attribute
//    do_test_error("|1\r\n,4.2\r\n,4.3\r\n"sv, error::expects_resp3_simple_type);

//    // number
//    // TODO: this should likely fail. We should look at the type in the node.
//    // do_test_error(":42\r\n"sv, error::not_a_double);

//    // big number
//    // TODO: this should likely fail. We should look at the type in the node.
//    // do_test_error("(1234\r\n"sv, error::not_a_double);

//    // boolean
//    do_test_error("#t\r\n"sv, error::not_a_double);
//    do_test_error("#f\r\n"sv, error::not_a_double);

//    // verbatim string
//    do_test_error("=7\r\ntxt:4.2\r\n"sv, error::not_a_double);
// }

}  // namespace

int main()
{
   test_success();

   return boost::report_errors();
}
