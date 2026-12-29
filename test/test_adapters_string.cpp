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

#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>

using namespace boost::redis;
using namespace std::literals;
using boost::system::error_code;
using boost::redis::test::custom_allocator;
using boost::redis::test::check_parse_error;
using boost::redis::test::parse_and_check;

namespace {

// Strings with custom allocators and char traits are supported
struct custom_traits : std::char_traits<char> { };

using custom_alloc_string = std::basic_string<char, std::char_traits<char>, custom_allocator<char>>;
using custom_traits_string = std::basic_string<char, custom_traits>;

// Required by BOOST_TEST_EQ. The standard operator<< requires
// the stream and the string to use the same char traits. Found by ADL.
std::ostream& operator<<(std::ostream& os, custom_traits_string const& s)
{
   return os.write(s.data(), static_cast<std::streamsize>(s.size()));
}

// All RESP3 string types can be parsed into strings
void test_success()
{
   // simple string
   parse_and_check("+hello\r\n"sv, "hello"s);

   // blob string
   parse_and_check("$5\r\nhello\r\n"sv, "hello"s);

   // blob strings are binary-safe, so they can contain CRLF and NULL characters
   parse_and_check("$4\r\na\r\nb\r\n"sv, "a\r\nb"s);
   parse_and_check("$3\r\na\0b\r\n"sv, "a\0b"s);

   // verbatim string. The encoding prefix is not removed
   parse_and_check("=9\r\ntxt:hello\r\n"sv, "txt:hello"s);

   // streamed string. Parts are concatenated
   parse_and_check("$?\r\n;2\r\nhe\r\n;3\r\nllo\r\n;0\r\n"sv, "hello"s);
}

// Other scalar RESP3 types are accepted, and their textual representation is stored
void test_other_resp3_types()
{
   parse_and_check(":42\r\n"sv, "42"s);    // number
   parse_and_check(":-42\r\n"sv, "-42"s);  // number
   parse_and_check(",4.2\r\n"sv, "4.2"s);  // doublean
   parse_and_check(",inf\r\n"sv, "inf"s);  // doublean
   parse_and_check("#t\r\n"sv, "t"s);      // boolean
   parse_and_check("#f\r\n"sv, "f"s);      // boolean
   parse_and_check(
      "(3492890328409238509324850943850943825024385\r\n"sv,  // big number
      "3492890328409238509324850943850943825024385"s);
}

// Strings with custom allocators and char traits work
void test_custom_allocator_traits()
{
   // custom allocator
   parse_and_check("+hello\r\n"sv, custom_alloc_string("hello"));
   parse_and_check("$5\r\nhello\r\n"sv, custom_alloc_string("hello"));
   parse_and_check("$0\r\n\r\n"sv, custom_alloc_string());

   // custom char traits
   parse_and_check("+hello\r\n"sv, custom_traits_string("hello"));
   parse_and_check("$5\r\nhello\r\n"sv, custom_traits_string("hello"));
   parse_and_check("$0\r\n\r\n"sv, custom_traits_string());
}

// Empty strings are valid values
void test_empty()
{
   parse_and_check("+\r\n"sv, ""s);               // simple string
   parse_and_check("$0\r\n\r\n"sv, ""s);          // blob string
   parse_and_check("=4\r\ntxt:\r\n"sv, "txt:"s);  // verbatim string (only the encoding prefix)
   parse_and_check("$?\r\n;0\r\n"sv, ""s);        // streamed string
}

// Aggregate RESP3 types cause errors
void test_aggregates()
{
   // array
   check_parse_error<std::string>("*1\r\n+hello\r\n"sv, error::expects_resp3_simple_type);
   check_parse_error<std::string>("*0\r\n"sv, error::expects_resp3_simple_type);

   // push
   check_parse_error<std::string>(">1\r\n+hello\r\n"sv, error::expects_resp3_simple_type);
   check_parse_error<std::string>(">0\r\n"sv, error::expects_resp3_simple_type);

   // set
   check_parse_error<std::string>("~1\r\n+hello\r\n"sv, error::expects_resp3_simple_type);
   check_parse_error<std::string>("~0\r\n"sv, error::expects_resp3_simple_type);

   // map
   check_parse_error<std::string>("%1\r\n+hello\r\n+world\r\n"sv, error::expects_resp3_simple_type);
   check_parse_error<std::string>("%0\r\n"sv, error::expects_resp3_simple_type);

   // attribute
   check_parse_error<std::string>("|1\r\n+hello\r\n+world\r\n"sv, error::expects_resp3_simple_type);
   check_parse_error<std::string>("|0\r\n"sv, error::expects_resp3_simple_type);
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
