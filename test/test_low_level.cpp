/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

// clang-format off

#include <boost/redis/adapter/adapt.hpp>
#include <boost/redis/request.hpp>
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/response.hpp>

#include <boost/core/lightweight_test.hpp>

#include <map>
#include <optional>
#include <sstream>

// TODO: Test with empty strings.

namespace {

namespace redis = boost::redis;
namespace resp3 = boost::redis::resp3;
using boost::system::error_code;
using boost::redis::request;
using boost::redis::response;
using boost::redis::generic_response;
using boost::redis::adapter::result;
using boost::redis::resp3::parser;
using boost::redis::resp3::parse;
using boost::redis::consume_one;
using boost::redis::error;

using boost::redis::adapter::adapt2;

// clang-format off

// TODO: Test a streamed string that is not finished with a string of
// size 0 but other command comes in.
generic_response streamed_string_e1
{{ {boost::redis::resp3::type::streamed_string, 0, 1, ""}
, {boost::redis::resp3::type::streamed_string_part, 0, 1, "Hell"}
, {boost::redis::resp3::type::streamed_string_part, 0, 1, "o wor"}
, {boost::redis::resp3::type::streamed_string_part, 0, 1, "d"}
, {boost::redis::resp3::type::streamed_string_part, 0, 1, ""}
}};

generic_response const push_e1a
  {{ {resp3::type::push,          4UL, 0UL, {}}
   , {resp3::type::simple_string, 0UL, 1UL, "pubsub"}
   , {resp3::type::simple_string, 0UL, 1UL, "message"}
   , {resp3::type::simple_string, 0UL, 1UL, "some-channel"}
   , {resp3::type::simple_string, 0UL, 1UL, "some message"}
  }};

generic_response const set_expected1a
   {{{resp3::type::set,            6UL, 0UL, {}}
   , {resp3::type::simple_string,  0UL, 1UL, {"orange"}}
   , {resp3::type::simple_string,  0UL, 1UL, {"apple"}}
   , {resp3::type::simple_string,  0UL, 1UL, {"one"}}
   , {resp3::type::simple_string,  0UL, 1UL, {"two"}}
   , {resp3::type::simple_string,  0UL, 1UL, {"three"}}
   , {resp3::type::simple_string,  0UL, 1UL, {"orange"}}
  }};

//-----------------------------------------------------------------------------------


std::string get_type_as_str(boost::redis::resp3::type t)
{
   std::ostringstream ss;
   ss << t;
   return ss.str();
}

void test_type_string()
{
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::array).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::push).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::set).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::map).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::attribute).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::simple_string).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::simple_error).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::number).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::doublean).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::boolean).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::big_number).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::null).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::blob_error).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::verbatim_string).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::blob_string).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::streamed_string_part).empty());
   BOOST_TEST(!get_type_as_str(boost::redis::resp3::type::invalid).empty());
}

void test_type_convert()
{
   using boost::redis::resp3::to_code;
   using boost::redis::resp3::to_type;
   using boost::redis::resp3::type;

#define CHECK_CASE(A) BOOST_TEST_EQ(to_type(to_code(type::A)), type::A);
   CHECK_CASE(array);
   CHECK_CASE(push);
   CHECK_CASE(set);
   CHECK_CASE(map);
   CHECK_CASE(attribute);
   CHECK_CASE(simple_string);
   CHECK_CASE(simple_error);
   CHECK_CASE(number);
   CHECK_CASE(doublean);
   CHECK_CASE(boolean);
   CHECK_CASE(big_number);
   CHECK_CASE(null);
   CHECK_CASE(blob_error);
   CHECK_CASE(verbatim_string);
   CHECK_CASE(blob_string);
   CHECK_CASE(streamed_string_part);
#undef CHECK_CASE
}

// TODO: This was an experiment, I will resume implementing this
// later.
void test_adapter_as()
{
   result<std::set<std::string>> set;
   auto adapter = adapt2(set);

   for (auto const& e : set_expected1a.value()) {
      error_code ec;
      adapter.on_node(e, ec);
   }
}

void test_cancel_one_1()
{
   auto resp = push_e1a;
   BOOST_TEST(resp.has_value());

   consume_one(resp);
   BOOST_TEST(resp.value().empty());
}

void test_cancel_one_empty()
{
   generic_response resp;
   BOOST_TEST(resp.has_value());

   consume_one(resp);
   BOOST_TEST(resp.value().empty());
}

void test_cancel_one_has_error()
{
   generic_response resp = boost::redis::adapter::error{resp3::type::simple_string, {}};
   BOOST_TEST(resp.has_error());

   consume_one(resp);
   BOOST_TEST(resp.has_error());
}

void test_cancel_one_has_does_not_consume_past_the_end()
{
   auto resp = push_e1a;
   BOOST_TEST(resp.has_value());
   resp.value().insert(
      std::cend(resp.value()),
      std::cbegin(push_e1a.value()),
      std::cend(push_e1a.value()));

   consume_one(resp);

   BOOST_TEST_EQ(resp.value().size(), push_e1a.value().size());
}

void test_cancel_one_incompatible_depth()
{
   auto resp = streamed_string_e1;
   BOOST_TEST(resp.has_value());

   error_code ec;
   consume_one(resp, ec);

   error_code expected = error::incompatible_node_depth;
   BOOST_TEST_EQ(ec, expected);

   BOOST_TEST_EQ(resp.value().size(), push_e1a.value().size());
}

}

int main()
{
   test_type_string();
   test_type_convert();
   test_adapter_as();
   test_cancel_one_1();
   test_cancel_one_empty();
   test_cancel_one_has_error();
   test_cancel_one_has_does_not_consume_past_the_end();
   test_cancel_one_incompatible_depth();

   return boost::report_errors();
}

// clang-format on
