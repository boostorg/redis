/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#include <boost/redis/adapter/adapt.hpp>
#include <boost/redis/adapter/result.hpp>
#include <boost/redis/error.hpp>
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/resp3/type.hpp>
#include <boost/redis/response.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/system/error_code.hpp>

#include "std_operators.hpp"

#include <array>
#include <iostream>
#include <list>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

using namespace boost::redis;
using namespace std::literals;
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::system::error_code;

// std::optional<T> can be used with any T that is supported by the adapters
// (scalars, custom types and containers). A RESP3 NULL yields an empty optional.
// Optionals as container elements are tested with each container type.

namespace {

// A user-defined type, to check that adapters use the boost_redis_from_bulk customization point
struct custom_value {
   bool is_magic{false};

   friend bool operator==(custom_value lhs, custom_value rhs) noexcept
   {
      return lhs.is_magic == rhs.is_magic;
   }
   friend std::ostream& operator<<(std::ostream& os, custom_value v)
   {
      return os << "custom_value{" << v.is_magic << "}";
   }
};

void boost_redis_from_bulk(custom_value& to, resp3::node_view const& node, error_code&)
{
   to.is_magic = node.value == "magic";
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

template <class T>
void do_test_success(
   std::string_view input,
   std::optional<T> expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<std::optional<T>> value;
   bool ok = true;
   ok &= BOOST_TEST_EQ(do_parse(input, value), error_code());
   ok &= BOOST_TEST_EQ(value, response<std::optional<T>>{std::move(expected)});
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

template <class T>
void do_test_error(
   std::string_view input,
   error_code expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   response<std::optional<T>> value;
   if (!BOOST_TEST_EQ(do_parse(input, value), expected))
      std::cerr << "  Called from " << loc << std::endl;
}

// optional<scalar> works, and the usual conversions apply
void test_scalar()
{
   // ints
   do_test_success<int>(":42\r\n"sv, 42);
   do_test_success<int>("+42\r\n"sv, 42);
   do_test_success<int>("$2\r\n42\r\n"sv, 42);

   // doubles
   do_test_success<double>(",4.2\r\n"sv, 4.2);
   do_test_success<double>("+4.2\r\n"sv, 4.2);

   // bools
   do_test_success<bool>("#t\r\n"sv, true);
   do_test_success<bool>("#f\r\n"sv, false);
   do_test_success<bool>("+t\r\n"sv, true);

   // strings
   do_test_success<std::string>("+abc\r\n"sv, "abc"s);
   do_test_success<std::string>("$3\r\nabc\r\n"sv, "abc"s);
   do_test_success<std::string>(":42\r\n"sv, "42"s);

   // An empty string is not a NULL
   do_test_success<std::string>("$0\r\n\r\n"sv, ""s);
}

// A RESP3 NULL yields an empty optional
void test_scalar_null()
{
   do_test_success<int>("_\r\n"sv, std::nullopt);
   do_test_success<double>("_\r\n"sv, std::nullopt);
   do_test_success<bool>("_\r\n"sv, std::nullopt);
   do_test_success<std::string>("_\r\n"sv, std::nullopt);
}

// Conversion errors are propagated
void test_scalar_error()
{
   do_test_error<int>("+abc\r\n"sv, error::not_a_number);
   do_test_error<double>("+abc\r\n"sv, error::not_a_double);

   // Aggregates are rejected
   do_test_error<int>("*1\r\n:1\r\n"sv, error::expects_resp3_simple_type);
   do_test_error<std::string>("%1\r\n+a\r\n+b\r\n"sv, error::expects_resp3_simple_type);
}

// RESP3 errors are stored in the response, like with non-optional types
void test_scalar_resp3_error()
{
   const adapter::error expected{resp3::type::simple_error, "ERR something"};
   response<std::optional<int>> value;
   BOOST_TEST_EQ(do_parse("-ERR something\r\n"sv, value), error_code());
   BOOST_TEST_EQ(value, response<std::optional<int>>{expected});
}

void test_container_resp3_error()
{
   const adapter::error expected{resp3::type::blob_error, "ERR"};
   response<std::optional<std::vector<int>>> value;
   BOOST_TEST_EQ(do_parse("!3\r\nERR\r\n"sv, value), error_code());
   BOOST_TEST_EQ(value, response<std::optional<std::vector<int>>>{expected});
}

// optional<custom_type> works
void test_custom_type()
{
   do_test_success<custom_value>("+magic\r\n"sv, custom_value{true});
   do_test_success<custom_value>("+other\r\n"sv, custom_value{false});
   do_test_success<custom_value>("_\r\n"sv, std::nullopt);
}

// optional<container> works
void test_container()
{
   // array-like
   do_test_success<std::vector<int>>("*2\r\n:1\r\n:2\r\n"sv, std::vector<int>{1, 2});
   do_test_success<std::vector<int>>("*2\r\n+1\r\n$1\r\n2\r\n"sv, std::vector<int>{1, 2});
   do_test_success<std::list<std::string>>(
      "*2\r\n+ab\r\n+cd\r\n"sv,
      std::list<std::string>{"ab", "cd"});
   do_test_success<std::array<int, 2>>("*2\r\n:1\r\n:2\r\n"sv, std::array<int, 2>{1, 2});

   // sets
   do_test_success<std::set<std::string>>(
      "~2\r\n+ab\r\n+cd\r\n"sv,
      std::set<std::string>{"ab", "cd"});

   // maps
   do_test_success<std::map<std::string, int>>(
      "%2\r\n+ab\r\n:1\r\n+cd\r\n:2\r\n"sv,
      std::map<std::string, int>{
         {"ab", 1},
         {"cd", 2}
   });

   // Element types: optionals and custom types
   do_test_success<std::vector<std::optional<int>>>(
      "*2\r\n:1\r\n_\r\n"sv,
      std::vector<std::optional<int>>{1, std::nullopt});
   do_test_success<std::vector<custom_value>>(
      "*2\r\n+magic\r\n+other\r\n"sv,
      std::vector<custom_value>{custom_value{true}, custom_value{false}});

   // An empty container is not a NULL
   do_test_success<std::vector<int>>("*0\r\n"sv, std::vector<int>{});
   do_test_success<std::set<std::string>>("~0\r\n"sv, std::set<std::string>{});
   do_test_success<std::map<std::string, int>>("%0\r\n"sv, std::map<std::string, int>{});
}

// A RESP3 NULL yields an empty optional
void test_container_null()
{
   do_test_success<std::vector<int>>("_\r\n"sv, std::nullopt);
   do_test_success<std::list<std::string>>("_\r\n"sv, std::nullopt);
   do_test_success<std::array<int, 2>>("_\r\n"sv, std::nullopt);
   do_test_success<std::set<std::string>>("_\r\n"sv, std::nullopt);
   do_test_success<std::map<std::string, int>>("_\r\n"sv, std::nullopt);
}

// Errors are propagated
void test_container_error()
{
   // Unrelated RESP3 types
   do_test_error<std::list<std::string>>("+ab\r\n"sv, error::expects_resp3_aggregate);
   do_test_error<std::set<std::string>>("*1\r\n+ab\r\n"sv, error::expects_resp3_set);
   do_test_error<std::map<std::string, int>>("+ab\r\n"sv, error::expects_resp3_map);

   // An element fails parsing
   do_test_error<std::vector<int>>("*2\r\n:1\r\n+abc\r\n"sv, error::not_a_number);
   do_test_error<std::vector<int>>("*2\r\n:1\r\n_\r\n"sv, error::resp3_null);

   // Size mismatch
   do_test_error<std::array<int, 2>>("*1\r\n:1\r\n"sv, error::incompatible_size);
}

}  // namespace

int main()
{
   test_scalar();
   test_scalar_null();
   test_scalar_error();
   test_scalar_resp3_error();
   test_container_resp3_error();
   test_custom_type();
   test_container();
   test_container_null();
   test_container_error();

   return boost::report_errors();
}
