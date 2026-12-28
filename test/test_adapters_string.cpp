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

#include "std_operators.hpp"

#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>

using namespace boost::redis;
using namespace std::literals;
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::system::error_code;

namespace {

// Strings with custom allocators and char traits are supported
template <class T>
struct custom_allocator : std::allocator<T> {
   custom_allocator() = default;
   template <class U>
   custom_allocator(custom_allocator<U> const&) noexcept
   { }

   friend bool operator==(custom_allocator, custom_allocator) noexcept { return true; }
   friend bool operator!=(custom_allocator, custom_allocator) noexcept { return false; }
};

struct custom_traits : std::char_traits<char> { };

using custom_alloc_string = std::basic_string<char, std::char_traits<char>, custom_allocator<char>>;
using custom_traits_string = std::basic_string<char, custom_traits>;

// Required by BOOST_TEST_EQ. The standard operator<< requires
// the stream and the string to use the same char traits. Found by ADL.
std::ostream& operator<<(std::ostream& os, custom_traits_string const& s)
{
   return os.write(s.data(), static_cast<std::streamsize>(s.size()));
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

template <class T = std::string>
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

// All RESP3 string types can be parsed into strings
void test_success()
{
   // simple string
   do_test_success("+hello\r\n"sv, "hello"s);

   // blob string
   do_test_success("$5\r\nhello\r\n"sv, "hello"s);

   // blob strings are binary-safe, so they can contain CRLF and NULL characters
   do_test_success("$4\r\na\r\nb\r\n"sv, "a\r\nb"s);
   do_test_success("$3\r\na\0b\r\n"sv, "a\0b"s);

   // verbatim string. The encoding prefix is not removed
   do_test_success("=9\r\ntxt:hello\r\n"sv, "txt:hello"s);

   // streamed string. Parts are concatenated
   do_test_success("$?\r\n;2\r\nhe\r\n;3\r\nllo\r\n;0\r\n"sv, "hello"s);
}

// Other scalar RESP3 types are accepted, and their textual representation is stored
void test_other_resp3_types()
{
   do_test_success(":42\r\n"sv, "42"s);    // number
   do_test_success(":-42\r\n"sv, "-42"s);  // number
   do_test_success(",4.2\r\n"sv, "4.2"s);  // doublean
   do_test_success(",inf\r\n"sv, "inf"s);  // doublean
   do_test_success("#t\r\n"sv, "t"s);      // boolean
   do_test_success("#f\r\n"sv, "f"s);      // boolean
   do_test_success(
      "(3492890328409238509324850943850943825024385\r\n"sv,  // big number
      "3492890328409238509324850943850943825024385"s);
}

// Strings with custom allocators and char traits work
void test_custom_allocator_traits()
{
   // custom allocator
   do_test_success("+hello\r\n"sv, custom_alloc_string("hello"));
   do_test_success("$5\r\nhello\r\n"sv, custom_alloc_string("hello"));
   do_test_success("$0\r\n\r\n"sv, custom_alloc_string());

   // custom char traits
   do_test_success("+hello\r\n"sv, custom_traits_string("hello"));
   do_test_success("$5\r\nhello\r\n"sv, custom_traits_string("hello"));
   do_test_success("$0\r\n\r\n"sv, custom_traits_string());
}

// Empty strings are valid values
void test_empty()
{
   do_test_success("+\r\n"sv, ""s);               // simple string
   do_test_success("$0\r\n\r\n"sv, ""s);          // blob string
   do_test_success("=4\r\ntxt:\r\n"sv, "txt:"s);  // verbatim string (only the encoding prefix)
   do_test_success("$?\r\n;0\r\n"sv, ""s);        // streamed string
}

void do_test_error(
   std::string_view input,
   error_code expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<std::string> value;
   if (!BOOST_TEST_EQ(do_parse(input, value), expected))
      std::cerr << "  Called from " << loc << std::endl;
}

// Aggregate RESP3 types cause errors
void test_aggregates()
{
   // array
   do_test_error("*1\r\n+hello\r\n"sv, error::expects_resp3_simple_type);
   do_test_error("*0\r\n"sv, error::expects_resp3_simple_type);

   // push
   do_test_error(">1\r\n+hello\r\n"sv, error::expects_resp3_simple_type);
   do_test_error(">0\r\n"sv, error::expects_resp3_simple_type);

   // set
   do_test_error("~1\r\n+hello\r\n"sv, error::expects_resp3_simple_type);
   do_test_error("~0\r\n"sv, error::expects_resp3_simple_type);

   // map
   do_test_error("%1\r\n+hello\r\n+world\r\n"sv, error::expects_resp3_simple_type);
   do_test_error("%0\r\n"sv, error::expects_resp3_simple_type);

   // attribute
   do_test_error("|1\r\n+hello\r\n+world\r\n"sv, error::expects_resp3_simple_type);
   do_test_error("|0\r\n"sv, error::expects_resp3_simple_type);
}

}  // namespace

int main()
{
   test_success();
   test_other_resp3_types();
   test_custom_allocator_traits();
   test_empty();

   test_aggregates();

   return boost::report_errors();
}
