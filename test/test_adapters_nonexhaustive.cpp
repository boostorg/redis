/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#include <boost/redis/adapter/adapt.hpp>
#include <boost/redis/adapter/any_adapter.hpp>
#include <boost/redis/error.hpp>
#include <boost/redis/request.hpp>
#include <boost/redis/resp3/node.hpp>
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/resp3/type.hpp>
#include <boost/redis/response.hpp>

#include <boost/core/lightweight_test.hpp>
#include <boost/system/detail/error_code.hpp>
#include <boost/system/error_code.hpp>

#include "print_node.hpp"
#include "sansio_utils.hpp"
#include "std_operators.hpp"

#include <iostream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace resp3 = boost::redis::resp3;
using namespace boost::redis;
using namespace std::literals;

using boost::redis::error;
using boost::redis::generic_response;
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::system::error_code;
using resp3::node;
using resp3::node_view;
using resp3::to_string;
using resp3::tree;
using resp3::type;

namespace {

// Adapter tests that don't cover all bit patterns, like test_adapters.cpp does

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

// --- Integral types ---
void test_integrals()
{
   response<int> value;
   auto const msg = ":42\r\n"sv;
   BOOST_TEST_EQ(do_parse(msg, value), error_code());
   BOOST_TEST_EQ(value, response<int>(42));
}

}  // namespace

int main()
{
   // Simple adapters
   test_integrals();

   return boost::report_errors();
}
