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
#include <regex>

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
using array_type2 = result<std::array<int, 1>>;
using tuple8_type = result<response<
   std::string,
   std::string,
   std::string,
   std::string,
   std::string,
   std::string,
   std::string,
   std::string>>;

//-------------------------------------------------------------------

template <class Result>
struct expect {
   std::string in;
   Result expected;
   error_code ec{};
   resp3::type error_type = resp3::type::invalid;
};

template <class Result>
auto make_expected(
   std::string in,
   Result expected,
   error_code ec = {},
   resp3::type error_type = resp3::type::invalid)
{
   return expect<Result>{in, expected, ec, error_type};
}

template <class Result>
void test_sync(expect<Result> e)
{
   std::string print_str = std::regex_replace(e.in,std::regex("(\r\n)"),"\\r\\n");
   std::cout << "=========================\n" << print_str << std::endl;
   parser p;
   Result result;
   auto adapter = adapt2(result);
   error_code ec;
   auto const res = parse(p, e.in, adapter, ec);

   BOOST_TEST(res);  // None of these tests need more data.

   if (ec) {
      BOOST_TEST_EQ(ec, e.ec);
      return;
   }

   if (result.has_value()) {
      BOOST_TEST(bool(result == e.expected));
      BOOST_TEST_EQ(e.in.size(), p.get_consumed());
   } else {
      BOOST_TEST_EQ(result.error().data_type, e.error_type);
   }
}

auto make_blob()
{
   std::string str(100000, 'a');
   str[1000] = '\r';
   str[1001] = '\n';
   return str;
}

auto const blob = make_blob();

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

generic_response streamed_string_e2
{{{resp3::type::streamed_string, 0UL, 1UL, {}}, {resp3::type::streamed_string_part, 0UL, 1UL, {}} }};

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

tuple8_type const map_e1f
{ std::string{"key1"}, std::string{"value1"}
, std::string{"key2"}, std::string{"value2"}
, std::string{"key3"}, std::string{"value3"}
, std::string{"key3"}, std::string{"value3"}
};

#define S02a  "$?\r\n;0\r\n"
#define S02b  "$?\r\n;4\r\nHell\r\n;5\r\no wor\r\n;1\r\nd\r\n;0\r\n"
#define S03b  "%4\r\n$4\r\nkey1\r\n$6\r\nvalue1\r\n$4\r\nkey2\r\n$6\r\nvalue2\r\n$4\r\nkey3\r\n$6\r\nvalue3\r\n$4\r\nkey3\r\n$6\r\nvalue3\r\n"
#define S04f  "*1\r\n*1\r\n$2\r\nab\r\n"

#define NUMBER_TEST_CONDITIONS(test) \
   test(make_expected(S02a, streamed_string_e2)); \
   test(make_expected(S02b, result<int>{}, boost::redis::error::not_a_number)); \
   test(make_expected(S02b, streamed_string_e1)); \
   test(make_expected(S03b, map_e1f));\
   test(make_expected(S04f, array_type2{}, boost::redis::error::nested_aggregate_not_supported));

void test_sansio(){NUMBER_TEST_CONDITIONS(test_sync)}

//-----------------------------------------------------------------------------------
void check_error(char const* name, boost::redis::error ev)
{
   auto const ec = boost::redis::make_error_code(ev);
   auto const& cat = ec.category();
   BOOST_TEST_EQ(std::string(ec.category().name()), name);
   BOOST_TEST_NOT(ec.message().empty());
   BOOST_TEST(cat.equivalent(
      static_cast<std::underlying_type<boost::redis::error>::type>(ev),
      ec.category().default_error_condition(
         static_cast<std::underlying_type<boost::redis::error>::type>(ev))));
   BOOST_TEST(cat.equivalent(ec, static_cast<std::underlying_type<boost::redis::error>::type>(ev)));
}

void test_cover_error()
{
   check_error("boost.redis", boost::redis::error::invalid_data_type);
   check_error("boost.redis", boost::redis::error::not_a_number);
   check_error("boost.redis", boost::redis::error::exceeeds_max_nested_depth);
   check_error("boost.redis", boost::redis::error::unexpected_bool_value);
   check_error("boost.redis", boost::redis::error::empty_field);
   check_error("boost.redis", boost::redis::error::expects_resp3_simple_type);
   check_error("boost.redis", boost::redis::error::expects_resp3_aggregate);
   check_error("boost.redis", boost::redis::error::expects_resp3_map);
   check_error("boost.redis", boost::redis::error::expects_resp3_set);
   check_error("boost.redis", boost::redis::error::nested_aggregate_not_supported);
   check_error("boost.redis", boost::redis::error::resp3_simple_error);
   check_error("boost.redis", boost::redis::error::resp3_blob_error);
   check_error("boost.redis", boost::redis::error::incompatible_size);
   check_error("boost.redis", boost::redis::error::not_a_double);
   check_error("boost.redis", boost::redis::error::resp3_null);
   check_error("boost.redis", boost::redis::error::not_connected);
   check_error("boost.redis", boost::redis::error::resolve_timeout);
   check_error("boost.redis", boost::redis::error::connect_timeout);
   check_error("boost.redis", boost::redis::error::pong_timeout);
   check_error("boost.redis", boost::redis::error::ssl_handshake_timeout);
   check_error("boost.redis", boost::redis::error::sync_receive_push_failed);
   check_error("boost.redis", boost::redis::error::incompatible_node_depth);
   check_error("boost.redis", boost::redis::error::resp3_hello);
   check_error("boost.redis", boost::redis::error::exceeds_maximum_read_buffer_size);
   check_error("boost.redis", boost::redis::error::write_timeout);
   check_error("boost.redis", boost::redis::error::sentinel_unix_sockets_unsupported);
   check_error("boost.redis", boost::redis::error::sentinel_resolve_failed);
   check_error("boost.redis", boost::redis::error::role_check_failed);
   check_error("boost.redis", boost::redis::error::expects_resp3_string);
   check_error("boost.redis", boost::redis::error::expects_resp3_array);
}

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
   test_sansio();
   test_cover_error();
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
