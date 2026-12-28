/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#include <boost/redis/adapter/adapt.hpp>
#include <boost/redis/adapter/result.hpp>
#include <boost/redis/resp3/flat_tree.hpp>
#include <boost/redis/resp3/node.hpp>
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/resp3/tree.hpp>
#include <boost/redis/resp3/type.hpp>
#include <boost/redis/response.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/core/span.hpp>
#include <boost/system/error_code.hpp>

#include "print_node.hpp"
#include "sansio_utils.hpp"

#include <iostream>
#include <string_view>
#include <system_error>
#include <tuple>
#include <vector>

using namespace boost::redis;
using namespace std::literals;
using boost::redis::adapter::result;
using boost::redis::resp3::flat_tree;
using boost::redis::resp3::node_view;
using boost::redis::resp3::parse;
using boost::redis::resp3::parser;
using boost::redis::resp3::tree;
using boost::redis::resp3::type;
using boost::system::error_code;

// tree and flat_tree store all the nodes they receive, including RESP3 errors and NULLs.
// result<tree>, result<flat_tree>, response<tree> and response<flat_tree>
// store RESP3 errors (at any depth) as an error, but NULLs are stored as regular nodes.

namespace {

template <class T>
error_code do_parse(std::string_view from, T& into)
{
   parser p;
   error_code ec;
   // ADL doesn't find boost_redis_adapt for trees
   auto adapter = adapter::boost_redis_adapt(into);
   bool done = parse(p, from, adapter, ec);
   if (!done)
      return std::make_error_code(std::errc::bad_message);
   if (ec)
      return ec;
   return {};
}

bool check_nodes(tree const& t, boost::span<node_view const> expected)
{
   return BOOST_TEST_ALL_EQ(t.begin(), t.end(), expected.begin(), expected.end());
}

bool check_nodes(flat_tree const& t, boost::span<node_view const> expected)
{
   bool ok = BOOST_TEST_ALL_EQ(t.begin(), t.end(), expected.begin(), expected.end());
   ok &= BOOST_TEST_EQ(t.get_total_msgs(), 1u);
   return ok;
}

// Parses input into T, which is a tree or flat_tree, and checks the resulting nodes
template <class T>
bool check_plain(std::string_view input, boost::span<node_view const> expected)
{
   T value;
   bool ok = true;
   ok &= BOOST_TEST_EQ(do_parse(input, value), error_code());
   ok &= check_nodes(value, expected);
   return ok;
}

// Checks that a result<T> contains the expected nodes
template <class T>
bool check_success(result<T> const& value, boost::span<node_view const> expected)
{
   if (BOOST_TEST(value.has_value()))
      return check_nodes(*value, expected);
   return false;
}

// Checks that a result<T> contains the expected error
template <class T>
bool check_error(result<T> const& value, adapter::error const& expected)
{
   if (BOOST_TEST(value.has_error()))
      return BOOST_TEST_EQ(value.error(), expected);
   return false;
}

// Parses input into result<T>, and checks that it contains the expected nodes
template <class T>
bool check_result_success(std::string_view input, boost::span<node_view const> expected)
{
   result<T> value;
   bool ok = true;
   ok &= BOOST_TEST_EQ(do_parse(input, value), error_code());
   ok &= check_success(value, expected);
   return ok;
}

// Parses input into response<T>, and checks that it contains the expected nodes
template <class T>
bool check_response_success(std::string_view input, boost::span<node_view const> expected)
{
   response<T> value;
   bool ok = true;
   ok &= BOOST_TEST_EQ(do_parse(input, value), error_code());
   ok &= check_success(std::get<0>(value), expected);
   return ok;
}

// Parses input into result<T>, and checks that it contains the expected error
template <class T>
bool check_result_error(std::string_view input, adapter::error const& expected)
{
   result<T> value;
   bool ok = true;
   ok &= BOOST_TEST_EQ(do_parse(input, value), error_code());
   ok &= check_error(value, expected);
   return ok;
}

// Parses input into response<T>, and checks that it contains the expected error
template <class T>
bool check_response_error(std::string_view input, adapter::error const& expected)
{
   response<T> value;
   bool ok = true;
   ok &= BOOST_TEST_EQ(do_parse(input, value), error_code());
   ok &= check_error(std::get<0>(value), expected);
   return ok;
}

// All types store the nodes
void do_test_success(
   std::string_view input,
   std::vector<node_view> const& expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   bool ok = true;
   ok &= check_plain<tree>(input, expected);
   ok &= check_result_success<tree>(input, expected);
   ok &= check_response_success<tree>(input, expected);
   ok &= check_plain<flat_tree>(input, expected);
   ok &= check_result_success<flat_tree>(input, expected);
   ok &= check_response_success<flat_tree>(input, expected);
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

// tree and flat_tree store the nodes, including the error ones.
// result<T> and response<T> contain an error
void do_test_error(
   std::string_view input,
   std::vector<node_view> const& expected_nodes,
   adapter::error const& expected_error,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   bool ok = true;
   ok &= check_plain<tree>(input, expected_nodes);
   ok &= check_result_error<tree>(input, expected_error);
   ok &= check_response_error<tree>(input, expected_error);
   ok &= check_plain<flat_tree>(input, expected_nodes);
   ok &= check_result_error<flat_tree>(input, expected_error);
   ok &= check_response_error<flat_tree>(input, expected_error);
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

// All simple, non-error types
void test_success_simple()
{
   do_test_success(
      "+abc\r\n"sv,
      {
         {type::simple_string, 0u, 0u, "abc"},
   });
   do_test_success(
      "+\r\n"sv,
      {
         {type::simple_string, 0u, 0u, ""},
   });
   do_test_success(
      "$3\r\nabc\r\n"sv,
      {
         {type::blob_string, 0u, 0u, "abc"},
   });
   do_test_success(
      "$0\r\n\r\n"sv,
      {
         {type::blob_string, 0u, 0u, ""},
   });
   do_test_success(
      ":42\r\n"sv,
      {
         {type::number, 0u, 0u, "42"},
   });
   do_test_success(
      ",4.2\r\n"sv,
      {
         {type::doublean, 0u, 0u, "4.2"},
   });
   do_test_success(
      "#t\r\n"sv,
      {
         {type::boolean, 0u, 0u, "t"},
   });
   do_test_success(
      "(12345678901234567890\r\n"sv,
      {
         {type::big_number, 0u, 0u, "12345678901234567890"},
   });
   do_test_success(
      "=7\r\ntxt:abc\r\n"sv,
      {
         {type::verbatim_string, 0u, 0u, "txt:abc"},
   });
}

// All aggregate types
void test_success_aggregate()
{
   do_test_success(
      "*2\r\n+abc\r\n:42\r\n"sv,
      {
         {type::array,         2u, 0u, ""   },
         {type::simple_string, 0u, 1u, "abc"},
         {type::number,        0u, 1u, "42" },
   });
   do_test_success(
      ">2\r\n+abc\r\n:42\r\n"sv,
      {
         {type::push,          2u, 0u, ""   },
         {type::simple_string, 0u, 1u, "abc"},
         {type::number,        0u, 1u, "42" },
   });
   do_test_success(
      "~2\r\n+abc\r\n:42\r\n"sv,
      {
         {type::set,           2u, 0u, ""   },
         {type::simple_string, 0u, 1u, "abc"},
         {type::number,        0u, 1u, "42" },
   });
   do_test_success(
      "%1\r\n+abc\r\n:42\r\n"sv,
      {
         {type::map,           1u, 0u, ""   },
         {type::simple_string, 0u, 1u, "abc"},
         {type::number,        0u, 1u, "42" },
   });
   do_test_success(
      "|1\r\n+abc\r\n:42\r\n"sv,
      {
         {type::attribute,     1u, 0u, ""   },
         {type::simple_string, 0u, 1u, "abc"},
         {type::number,        0u, 1u, "42" },
   });

   // Empty aggregates
   do_test_success(
      "*0\r\n"sv,
      {
         {type::array, 0u, 0u, ""},
   });
   do_test_success(
      "%0\r\n"sv,
      {
         {type::map, 0u, 0u, ""},
   });

   // Nested aggregates
   do_test_success(
      "*3\r\n"
      "%1\r\n+key\r\n*2\r\n:1\r\n,2.5\r\n"
      "~0\r\n"
      "$3\r\nabc\r\n"sv,
      {
         {type::array,         3u, 0u, ""   },
         {type::map,           1u, 1u, ""   },
         {type::simple_string, 0u, 2u, "key"},
         {type::array,         2u, 2u, ""   },
         {type::number,        0u, 3u, "1"  },
         {type::doublean,      0u, 3u, "2.5"},
         {type::set,           0u, 1u, ""   },
         {type::blob_string,   0u, 1u, "abc"},
   });
}

// NULLs are stored as nodes by all types, at any depth
void test_null()
{
   do_test_success(
      "_\r\n"sv,
      {
         {type::null, 0u, 0u, ""},
   });
   do_test_success(
      "*2\r\n_\r\n+abc\r\n"sv,
      {
         {type::array,         2u, 0u, ""   },
         {type::null,          0u, 1u, ""   },
         {type::simple_string, 0u, 1u, "abc"},
   });
   do_test_success(
      "%1\r\n+abc\r\n*1\r\n_\r\n"sv,
      {
         {type::map,           1u, 0u, ""   },
         {type::simple_string, 0u, 1u, "abc"},
         {type::array,         1u, 1u, ""   },
         {type::null,          0u, 2u, ""   },
   });
}

// Top-level errors
void test_error_simple()
{
   do_test_error(
      "-ERR something\r\n"sv,
      {
         {type::simple_error, 0u, 0u, "ERR something"},
   },
      {type::simple_error, "ERR something"});
   do_test_error(
      "-\r\n"sv,
      {
         {type::simple_error, 0u, 0u, ""},
   },
      {type::simple_error, ""});
   do_test_error(
      "!3\r\nerr\r\n"sv,
      {
         {type::blob_error, 0u, 0u, "err"},
   },
      {type::blob_error, "err"});
   do_test_error(
      "!0\r\n\r\n"sv,
      {
         {type::blob_error, 0u, 0u, ""},
   },
      {type::blob_error, ""});
}

// Errors nested in aggregates
void test_error_nested()
{
   // As the last element
   do_test_error(
      "*2\r\n+abc\r\n-ERR\r\n"sv,
      {
         {type::array,         2u, 0u, ""   },
         {type::simple_string, 0u, 1u, "abc"},
         {type::simple_error,  0u, 1u, "ERR"},
   },
      {type::simple_error, "ERR"});

   // As the first element
   do_test_error(
      ">2\r\n!3\r\nerr\r\n+abc\r\n"sv,
      {
         {type::push,          2u, 0u, ""   },
         {type::blob_error,    0u, 1u, "err"},
         {type::simple_string, 0u, 1u, "abc"},
   },
      {type::blob_error, "err"});

   // As a map key and value
   do_test_error(
      "%1\r\n-ERR\r\n+abc\r\n"sv,
      {
         {type::map,           1u, 0u, ""   },
         {type::simple_error,  0u, 1u, "ERR"},
         {type::simple_string, 0u, 1u, "abc"},
   },
      {type::simple_error, "ERR"});
   do_test_error(
      "%1\r\n+abc\r\n!3\r\nerr\r\n"sv,
      {
         {type::map,           1u, 0u, ""   },
         {type::simple_string, 0u, 1u, "abc"},
         {type::blob_error,    0u, 1u, "err"},
   },
      {type::blob_error, "err"});

   // Deeply nested
   do_test_error(
      "*2\r\n:1\r\n~1\r\n*1\r\n-ERR\r\n"sv,
      {
         {type::array,        2u, 0u, ""   },
         {type::number,       0u, 1u, "1"  },
         {type::set,          1u, 1u, ""   },
         {type::array,        1u, 2u, ""   },
         {type::simple_error, 0u, 3u, "ERR"},
   },
      {type::simple_error, "ERR"});

   // TODO: when there are several errors, result<tree> and result<flat_tree> report the
   // last one, while ignore reports the first one. These currently fail
   // do_test_error(
   //    "*2\r\n-ERR1\r\n-ERR2\r\n"sv,
   //    {
   //       {type::array,        2u, 0u, ""    },
   //       {type::simple_error, 0u, 1u, "ERR1"},
   //       {type::simple_error, 0u, 1u, "ERR2"},
   // },
   //    {type::simple_error, "ERR1"});
}

// Parsing several messages into the same object appends the nodes
void test_several_messages()
{
   constexpr std::string_view msg1 = "*1\r\n+abc\r\n";
   constexpr std::string_view msg2 = ":42\r\n";
   std::vector<node_view> expected{
      {type::array,         1u, 0u, ""   },
      {type::simple_string, 0u, 1u, "abc"},
      {type::number,        0u, 0u, "42" },
   };

   // tree
   {
      tree value;
      BOOST_TEST_EQ(do_parse(msg1, value), error_code());
      BOOST_TEST_EQ(do_parse(msg2, value), error_code());
      check_nodes(value, expected);
   }

   // result<tree>
   {
      result<tree> value;
      BOOST_TEST_EQ(do_parse(msg1, value), error_code());
      BOOST_TEST_EQ(do_parse(msg2, value), error_code());
      if (BOOST_TEST(value.has_value()))
         check_nodes(*value, expected);
   }

   // flat_tree
   {
      flat_tree value;
      BOOST_TEST_EQ(do_parse(msg1, value), error_code());
      BOOST_TEST_EQ(do_parse(msg2, value), error_code());
      BOOST_TEST_ALL_EQ(value.begin(), value.end(), expected.begin(), expected.end());
      BOOST_TEST_EQ(value.get_total_msgs(), 2u);
   }

   // result<flat_tree>
   {
      result<flat_tree> value;
      BOOST_TEST_EQ(do_parse(msg1, value), error_code());
      BOOST_TEST_EQ(do_parse(msg2, value), error_code());
      if (BOOST_TEST(value.has_value())) {
         BOOST_TEST_ALL_EQ(value->begin(), value->end(), expected.begin(), expected.end());
         BOOST_TEST_EQ(value->get_total_msgs(), 2u);
      }
   }
}

}  // namespace

int main()
{
   test_success_simple();
   test_success_aggregate();
   test_null();
   test_error_simple();
   test_error_nested();
   test_several_messages();

   return boost::report_errors();
}
