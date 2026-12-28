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

#include "std_operators.hpp"

#include <iostream>
#include <string>
#include <string_view>
#include <system_error>

using namespace boost::redis;
using namespace std::literals;
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::system::error_code;

// User-defined types can be used with the adapters by defining
// boost_redis_from_bulk, found via ADL.

namespace {

// Records the node it was parsed from, to check what boost_redis_from_bulk gets passed
struct custom_value {
   resp3::type data_type{resp3::type::invalid};
   std::string value;

   friend bool operator==(custom_value const& lhs, custom_value const& rhs) noexcept
   {
      return lhs.data_type == rhs.data_type && lhs.value == rhs.value;
   }
   friend std::ostream& operator<<(std::ostream& os, custom_value const& v)
   {
      return os << "custom_value{" << v.data_type << ", " << v.value << "}";
   }
};

// The error code reported by boost_redis_from_bulk
const error_code custom_error = std::make_error_code(std::errc::invalid_argument);

void boost_redis_from_bulk(custom_value& to, resp3::node_view const& node, error_code& ec)
{
   if (node.value == "error") {
      ec = custom_error;
      return;
   }
   to.data_type = node.data_type;
   to.value = node.value;
}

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
   custom_value expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<custom_value> value;
   bool ok = true;
   ok &= BOOST_TEST_EQ(do_parse(input, value), error_code());
   ok &= BOOST_TEST_EQ(value, response<custom_value>{std::move(expected)});
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

void do_test_error(
   std::string_view input,
   error_code expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<custom_value> value;
   if (!BOOST_TEST_EQ(do_parse(input, value), expected))
      std::cerr << "  Called from " << loc << std::endl;
}

// boost_redis_from_bulk is called with the node, for any simple type
void test_success()
{
   using resp3::type;

   do_test_success("+abc\r\n"sv, {type::simple_string, "abc"});
   do_test_success("$3\r\nabc\r\n"sv, {type::blob_string, "abc"});
   do_test_success("$0\r\n\r\n"sv, {type::blob_string, ""});
   do_test_success(":42\r\n"sv, {type::number, "42"});
   do_test_success(",4.2\r\n"sv, {type::doublean, "4.2"});
   do_test_success("#t\r\n"sv, {type::boolean, "t"});
   do_test_success("(12345678901234567890\r\n"sv, {type::big_number, "12345678901234567890"});
   do_test_success("=7\r\ntxt:abc\r\n"sv, {type::verbatim_string, "txt:abc"});
   // TODO: should streamed strings work?
}

// Errors reported by boost_redis_from_bulk are propagated
void test_error()
{
   do_test_error("+error\r\n"sv, custom_error);
   do_test_error("$5\r\nerror\r\n"sv, custom_error);
}

// Aggregate types are rejected before calling boost_redis_from_bulk
void test_incompatible_types()
{
   // array
   do_test_error("*1\r\n+abc\r\n"sv, error::expects_resp3_simple_type);

   // push
   do_test_error(">1\r\n+abc\r\n"sv, error::expects_resp3_simple_type);

   // set
   do_test_error("~1\r\n+abc\r\n"sv, error::expects_resp3_simple_type);

   // map
   do_test_error("%1\r\n+abc\r\n+def\r\n"sv, error::expects_resp3_simple_type);

   // attribute
   do_test_error("|1\r\n+abc\r\n+def\r\n"sv, error::expects_resp3_simple_type);
}

}  // namespace

int main()
{
   test_success();
   test_error();
   test_incompatible_types();

   return boost::report_errors();
}
