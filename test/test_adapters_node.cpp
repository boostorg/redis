//
// Copyright (c) 2026 Marcelo Zimbres Silva (mzimbres@gmail.com),
// Ruben Perez Hidalgo (rubenperez038 at gmail dot com)
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

#include <boost/redis/adapter/adapt.hpp>
#include <boost/redis/adapter/result.hpp>
#include <boost/redis/resp3/node.hpp>
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/resp3/type.hpp>
#include <boost/redis/response.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/system/error_code.hpp>

#include "print_node.hpp"
#include "sansio_utils.hpp"

#include <cstddef>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>

using namespace boost::redis;
using namespace std::literals;
using boost::redis::adapter::result;
using boost::redis::resp3::node;
using boost::redis::resp3::node_view;
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::redis::resp3::type;
using boost::system::error_code;

// A single node can be received as response<basic_node<String>>.
// Simple types are stored as the node. NULLs are stored as regular nodes.
// RESP3 errors are stored as an error.

namespace {

template <class String>
error_code do_parse(std::string_view from, response<resp3::basic_node<String>>& into)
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

template <class String>
bool check_value(const result<resp3::basic_node<String>>& r, const node_view& expected)
{
   return BOOST_TEST(r.has_value()) && BOOST_TEST_EQ(r.value(), expected);
}

template <class String>
bool check_error(const result<resp3::basic_node<String>>& r, const adapter::error& expected)
{
   return BOOST_TEST(r.has_error()) && BOOST_TEST_EQ(r.error(), expected);
}

void do_test_success(
   std::string_view input,
   const node_view& expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<node> resp;
   bool ok = BOOST_TEST_EQ(do_parse(input, resp), error_code());
   ok = ok && check_value(std::get<0>(resp), expected);
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

void do_test_error(
   std::string_view input,
   const adapter::error& expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<node> resp;
   bool ok = BOOST_TEST_EQ(do_parse(input, resp), error_code());
   ok = ok && check_error(std::get<0>(resp), expected);
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

// All simple, non-error types
void test_success_simple()
{
   do_test_success("+abc\r\n"sv, {type::simple_string, 0u, 0u, "abc"});
   do_test_success("+\r\n"sv, {type::simple_string, 0u, 0u, ""});
   do_test_success("$3\r\nabc\r\n"sv, {type::blob_string, 0u, 0u, "abc"});
   do_test_success("$0\r\n\r\n"sv, {type::blob_string, 0u, 0u, ""});
   do_test_success(":42\r\n"sv, {type::number, 0u, 0u, "42"});
   do_test_success(",4.2\r\n"sv, {type::doublean, 0u, 0u, "4.2"});
   do_test_success("#t\r\n"sv, {type::boolean, 0u, 0u, "t"});
   do_test_success(
      "(12345678901234567890\r\n"sv,
      {type::big_number, 0u, 0u, "12345678901234567890"});
   do_test_success("=7\r\ntxt:abc\r\n"sv, {type::verbatim_string, 0u, 0u, "txt:abc"});
}

// NULLs are stored as regular nodes
void test_null() { do_test_success("_\r\n"sv, {type::null, 0u, 0u, ""}); }

// RESP3 errors are stored as an error
void test_error()
{
   do_test_error("-ERR something\r\n"sv, {type::simple_error, "ERR something"});
   do_test_error("-\r\n"sv, {type::simple_error, ""});
   do_test_error("!3\r\nerr\r\n"sv, {type::blob_error, "err"});
   do_test_error("!0\r\n\r\n"sv, {type::blob_error, ""});
}

// TODO: the behavior with aggregates and streamed strings is not well defined. Currently:
//   - Every node overwrites the previous one, so "*2\r\n+a\r\n+b\r\n" results in
//     {type::simple_string, 0u, 1u, "b"}. Empty aggregates result in the aggregate node.
//   - An error followed by a regular node (e.g. "*2\r\n-ERR\r\n+a\r\n") throws from parse(),
//     because the adapter calls value() on a result containing an error.
//   - Streamed strings result in the last (empty) streamed_string_part node.

// Parsing into an object that already contains a value overwrites it
void test_overwrite()
{
   response<node> resp{
      node{type::array, 42u, 3u, "leftover"}
   };
   BOOST_TEST_EQ(do_parse(":42\r\n"sv, resp), error_code());
   check_value(std::get<0>(resp), {type::number, 0u, 0u, "42"});
}

// basic_node works with string types other than std::string
template <class T>
struct custom_allocator {
   using value_type = T;

   custom_allocator() = default;
   template <class U>
   custom_allocator(custom_allocator<U> const&) noexcept
   { }

   T* allocate(std::size_t n) { return std::allocator<T>{}.allocate(n); }
   void deallocate(T* p, std::size_t n) noexcept { std::allocator<T>{}.deallocate(p, n); }

   friend bool operator==(custom_allocator, custom_allocator) noexcept { return true; }
   friend bool operator!=(custom_allocator, custom_allocator) noexcept { return false; }
};

using custom_string = std::basic_string<char, std::char_traits<char>, custom_allocator<char>>;
using custom_node = resp3::basic_node<custom_string>;

void test_custom_string()
{
   // Success
   {
      response<custom_node> resp;
      BOOST_TEST_EQ(do_parse("+abc\r\n"sv, resp), error_code());
      check_value(std::get<0>(resp), {type::simple_string, 0u, 0u, "abc"});
   }

   // Error
   {
      response<custom_node> resp;
      BOOST_TEST_EQ(do_parse("-ERR\r\n"sv, resp), error_code());
      check_error(std::get<0>(resp), {type::simple_error, "ERR"});
   }
}

}  // namespace

int main()
{
   test_success_simple();
   test_null();
   test_error();
   test_overwrite();
   test_custom_string();

   return boost::report_errors();
}
