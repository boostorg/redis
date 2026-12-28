//
// Copyright (c) 2026 Marcelo Zimbres Silva (mzimbres@gmail.com),
// Ruben Perez Hidalgo (rubenperez038 at gmail dot com)
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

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

#include <cstddef>
#include <iostream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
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

// Utility functions to check trees on success cases
bool check_value(const tree& t, boost::span<node_view const> expected)
{
   return BOOST_TEST_ALL_EQ(t.begin(), t.end(), expected.begin(), expected.end());
}

bool check_value(const flat_tree& t, boost::span<node_view const> expected)
{
   bool ok = BOOST_TEST_ALL_EQ(t.begin(), t.end(), expected.begin(), expected.end());
   ok &= BOOST_TEST_EQ(t.get_total_msgs(), 1u);
   return ok;
}

template <class T>
bool check_value(const result<T>& r, boost::span<node_view const> expected)
{
   return BOOST_TEST(r.has_value()) && check_value(*r, expected);
}

template <class T>
bool check_error(const result<T>& r, const adapter::error& expected)
{
   return BOOST_TEST(r.has_error()) && BOOST_TEST_EQ(r.error(), expected);
}

// All types store the nodes
void do_test_success(
   std::string_view input,
   std::vector<node_view> const& expected,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   bool ok = true;

   {
      tree t;
      ok &= BOOST_TEST_EQ(do_parse(input, t), error_code());
      ok &= check_value(t, expected);
   }

   {
      result<tree> t;
      ok &= BOOST_TEST_EQ(do_parse(input, t), error_code());
      ok &= check_value(t, expected);
   }

   {
      response<tree> resp;
      ok &= BOOST_TEST_EQ(do_parse(input, resp), error_code());
      ok &= check_value(std::get<0>(resp), expected);
   }

   {
      flat_tree t;
      ok &= BOOST_TEST_EQ(do_parse(input, t), error_code());
      ok &= check_value(t, expected);
   }

   {
      result<flat_tree> t;
      ok &= BOOST_TEST_EQ(do_parse(input, t), error_code());
      ok &= check_value(t, expected);
   }

   {
      response<flat_tree> resp;
      ok &= BOOST_TEST_EQ(do_parse(input, resp), error_code());
      ok &= check_value(std::get<0>(resp), expected);
   }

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

   {
      tree t;
      ok &= BOOST_TEST_EQ(do_parse(input, t), error_code());
      ok &= check_value(t, expected_nodes);
   }

   {
      result<tree> t;
      ok &= BOOST_TEST_EQ(do_parse(input, t), error_code());
      ok &= check_error(t, expected_error);
   }

   {
      response<tree> resp;
      ok &= BOOST_TEST_EQ(do_parse(input, resp), error_code());
      ok &= check_error(std::get<0>(resp), expected_error);
   }

   {
      flat_tree t;
      ok &= BOOST_TEST_EQ(do_parse(input, t), error_code());
      ok &= check_value(t, expected_nodes);
   }

   {
      result<flat_tree> t;
      ok &= BOOST_TEST_EQ(do_parse(input, t), error_code());
      ok &= check_error(t, expected_error);
   }

   {
      response<flat_tree> resp;
      ok &= BOOST_TEST_EQ(do_parse(input, resp), error_code());
      ok &= check_error(std::get<0>(resp), expected_error);
   }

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

// Streamed strings are stored as the streamed_string node followed by all the parts.
// Note that the streamed_string node has depth 1, even when it's at the top level.
void test_streamed_string()
{
   do_test_success(
      "$?\r\n;4\r\nHell\r\n;5\r\no wor\r\n;1\r\nd\r\n;0\r\n"sv,
      {
         {type::streamed_string,      0u, 1u, ""     },
         {type::streamed_string_part, 0u, 1u, "Hell" },
         {type::streamed_string_part, 0u, 1u, "o wor"},
         {type::streamed_string_part, 0u, 1u, "d"    },
         {type::streamed_string_part, 0u, 1u, ""     },
   });

   // Empty
   do_test_success(
      "$?\r\n;0\r\n"sv,
      {
         {type::streamed_string,      0u, 1u, ""},
         {type::streamed_string_part, 0u, 1u, ""},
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
      BOOST_TEST_ALL_EQ(value.begin(), value.end(), expected.begin(), expected.end());
   }

   // result<tree>
   {
      result<tree> value;
      BOOST_TEST_EQ(do_parse(msg1, value), error_code());
      BOOST_TEST_EQ(do_parse(msg2, value), error_code());
      if (BOOST_TEST(value.has_value()))
         BOOST_TEST_ALL_EQ(value->begin(), value->end(), expected.begin(), expected.end());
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

// Parsing several messages into the same object, some of them errors.
// Later success messages don't clear the error, and only the last error is stored
template <class T>
void do_test_several_messages_errors()
{
   result<T> value;

   BOOST_TEST_EQ(do_parse("+message\r\n"sv, value), error_code());
   BOOST_TEST_EQ(do_parse("-Error\r\n"sv, value), error_code());
   BOOST_TEST_EQ(do_parse("+other data\r\n"sv, value), error_code());
   BOOST_TEST_EQ(do_parse("-Different err\r\n"sv, value), error_code());
   BOOST_TEST_EQ(do_parse("*1\r\n+last message\r\n"sv, value), error_code());

   check_error(value, {type::simple_error, "Different err"});
}

void test_several_messages_errors()
{
   do_test_several_messages_errors<tree>();
   do_test_several_messages_errors<flat_tree>();
}

// --- basic_tree with custom String and Allocator parameters ---
// TODO: this is supposed to work but it doesn't. Recover this when it does.
// template <class T>
// struct custom_allocator {
//    using value_type = T;

//    custom_allocator() = default;
//    template <class U>
//    custom_allocator(custom_allocator<U> const&) noexcept
//    { }

//    T* allocate(std::size_t n) { return std::allocator<T>{}.allocate(n); }
//    void deallocate(T* p, std::size_t n) noexcept { std::allocator<T>{}.deallocate(p, n); }

//    friend bool operator==(custom_allocator, custom_allocator) noexcept { return true; }
//    friend bool operator!=(custom_allocator, custom_allocator) noexcept { return false; }
// };

// using custom_string = std::basic_string<char, std::char_traits<char>, custom_allocator<char>>;

// template <class String>
// using custom_tree = resp3::basic_tree<String, custom_allocator<resp3::basic_node<String>>>;

// // Smoke test: TreeType is a basic_tree with non-default template parameters.
// // Checks that TreeType, result<TreeType> and response<TreeType> work.
// template <class TreeType>
// void test_basic_tree_smoke()
// {
//    constexpr std::string_view input = "*2\r\n+abc\r\n:42\r\n";
//    constexpr node_view expected[] = {
//       {type::array,         2u, 0u, ""   },
//       {type::simple_string, 0u, 1u, "abc"},
//       {type::number,        0u, 1u, "42" },
//    };

//    // Plain tree
//    {
//       TreeType t;
//       BOOST_TEST_EQ(do_parse(input, t), error_code());
//       BOOST_TEST_ALL_EQ(t.begin(), t.end(), std::begin(expected), std::end(expected));
//    }

//    // result<tree>
//    {
//       result<TreeType> t;
//       BOOST_TEST_EQ(do_parse(input, t), error_code());
//       if (BOOST_TEST(t.has_value()))
//          BOOST_TEST_ALL_EQ(t->begin(), t->end(), std::begin(expected), std::end(expected));
//    }

//    // response<tree>
//    {
//       response<TreeType> resp;
//       BOOST_TEST_EQ(do_parse(input, resp), error_code());
//       const auto& [t] = resp;
//       if (BOOST_TEST(t.has_value()))
//          BOOST_TEST_ALL_EQ(t->begin(), t->end(), std::begin(expected), std::end(expected));
//    }
// }

}  // namespace

int main()
{
   test_success_simple();
   test_success_aggregate();
   test_null();
   test_streamed_string();
   test_error_simple();
   test_error_nested();
   test_several_messages();
   test_several_messages_errors();
   // test_basic_tree_smoke<resp3::basic_tree<custom_string>>();
   // test_basic_tree_smoke<custom_tree<std::string>>();
   // test_basic_tree_smoke<custom_tree<custom_string>>();

   return boost::report_errors();
}
