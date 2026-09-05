/* Copyright (c) 2018-2025 Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#include <boost/redis/adapter/adapt.hpp>
#include <boost/redis/adapter/any_adapter.hpp>
#include <boost/redis/detail/read_buffer.hpp>
#include <boost/redis/request.hpp>
#include <boost/redis/resp3/node.hpp>
#include <boost/redis/resp3/serialization.hpp>
#include <boost/redis/resp3/type.hpp>
#include <boost/redis/response.hpp>

#include <boost/core/lightweight_test.hpp>

#include <iostream>
#include <string>

using namespace boost::redis;
using adapter::adapt2;
using adapter::result;
using resp3::tree;
using resp3::detail::deserialize;
using resp3::node;
using resp3::node_view;
using resp3::to_string;
using boost::system::error_code;
using boost::redis::adapter::detail::boost_redis_from_bulk;

namespace resp3 = boost::redis::resp3;

namespace {

#define RESP3_SET_PART1 "~6\r\n+orange\r"
#define RESP3_SET_PART2 "\n+apple\r\n+one"
#define RESP3_SET_PART3 "\r\n+two\r"
#define RESP3_SET_PART4 "\n+three\r\n+orange\r\n"
char const* resp3_set = RESP3_SET_PART1 RESP3_SET_PART2 RESP3_SET_PART3 RESP3_SET_PART4;

void test_low_level_sync_sans_io()
{
   try {
      result<std::set<std::string>> resp;

      error_code ec;
      deserialize(resp3_set, adapt2(resp), ec);
      BOOST_TEST_EQ(ec, error_code{});

      for (auto const& e : resp.value())
         std::cout << e << std::endl;

   } catch (std::exception const& e) {
      std::cerr << e.what() << std::endl;
      exit(EXIT_FAILURE);
   }
}

void test_issue_210_empty_set()
{
   try {
      result<std::tuple<
         result<int>,
         result<std::vector<std::string>>,
         result<std::string>,
         result<int>>>
         resp;

      char const* wire = "*4\r\n:1\r\n~0\r\n$25\r\nthis_should_not_be_in_set\r\n:2\r\n";

      error_code ec;
      deserialize(wire, adapt2(resp), ec);
      BOOST_TEST_EQ(ec, error_code{});

      BOOST_TEST_EQ(std::get<0>(resp.value()).value(), 1);
      BOOST_TEST(std::get<1>(resp.value()).value().empty());
      BOOST_TEST_EQ(std::get<2>(resp.value()).value(), "this_should_not_be_in_set");
      BOOST_TEST_EQ(std::get<3>(resp.value()).value(), 2);

   } catch (std::exception const& e) {
      std::cerr << e.what() << std::endl;
      exit(EXIT_FAILURE);
   }
}

void test_issue_210_non_empty_set_size_one()
{
   try {
      result<std::tuple<
         result<int>,
         result<std::vector<std::string>>,
         result<std::string>,
         result<int>>>
         resp;

      char const*
         wire = "*4\r\n:1\r\n~1\r\n$3\r\nfoo\r\n$25\r\nthis_should_not_be_in_set\r\n:2\r\n";

      error_code ec;
      deserialize(wire, adapt2(resp), ec);
      BOOST_TEST_EQ(ec, error_code{});

      BOOST_TEST_EQ(std::get<0>(resp.value()).value(), 1);
      BOOST_TEST_EQ(std::get<1>(resp.value()).value().size(), 1u);
      BOOST_TEST_EQ(std::get<1>(resp.value()).value().at(0), std::string{"foo"});
      BOOST_TEST_EQ(std::get<2>(resp.value()).value(), "this_should_not_be_in_set");
      BOOST_TEST_EQ(std::get<3>(resp.value()).value(), 2);

   } catch (std::exception const& e) {
      std::cerr << e.what() << std::endl;
      exit(EXIT_FAILURE);
   }
}

void test_issue_210_non_empty_set_size_two()
{
   try {
      result<std::tuple<
         result<int>,
         result<std::vector<std::string>>,
         result<std::string>,
         result<int>>>
         resp;

      char const* wire =
         "*4\r\n:1\r\n~2\r\n$3\r\nfoo\r\n$3\r\nbar\r\n$25\r\nthis_should_not_be_in_set\r\n:2\r\n";

      error_code ec;
      deserialize(wire, adapt2(resp), ec);
      BOOST_TEST_EQ(ec, error_code{});

      BOOST_TEST_EQ(std::get<0>(resp.value()).value(), 1);
      BOOST_TEST_EQ(std::get<1>(resp.value()).value().at(0), std::string{"foo"});
      BOOST_TEST_EQ(std::get<1>(resp.value()).value().at(1), std::string{"bar"});
      BOOST_TEST_EQ(std::get<2>(resp.value()).value(), "this_should_not_be_in_set");

   } catch (std::exception const& e) {
      std::cerr << e.what() << std::endl;
      exit(EXIT_FAILURE);
   }
}

void test_issue_210_no_nested()
{
   try {
      result<std::tuple<result<int>, result<std::string>, result<std::string>, result<std::string>>>
         resp;

      char const*
         wire = "*4\r\n:1\r\n$3\r\nfoo\r\n$3\r\nbar\r\n$25\r\nthis_should_not_be_in_set\r\n";

      error_code ec;
      deserialize(wire, adapt2(resp), ec);
      BOOST_TEST_EQ(ec, error_code{});

      BOOST_TEST_EQ(std::get<0>(resp.value()).value(), 1);
      BOOST_TEST_EQ(std::get<1>(resp.value()).value(), std::string{"foo"});
      BOOST_TEST_EQ(std::get<2>(resp.value()).value(), std::string{"bar"});
      BOOST_TEST_EQ(std::get<3>(resp.value()).value(), "this_should_not_be_in_set");

   } catch (std::exception const& e) {
      std::cerr << e.what() << std::endl;
      exit(EXIT_FAILURE);
   }
}

void test_issue_233_array_with_null()
{
   try {
      result<std::vector<std::optional<std::string>>> resp;

      char const* wire = "*3\r\n+one\r\n_\r\n+two\r\n";

      error_code ec;
      deserialize(wire, adapt2(resp), ec);
      BOOST_TEST_EQ(ec, error_code{});

      BOOST_TEST_EQ(resp.value().at(0).value(), "one");
      BOOST_TEST(!resp.value().at(1).has_value());
      BOOST_TEST_EQ(resp.value().at(2).value(), "two");

   } catch (std::exception const& e) {
      std::cerr << e.what() << std::endl;
      exit(EXIT_FAILURE);
   }
}

void test_issue_233_optional_array_with_null()
{
   try {
      result<std::optional<std::vector<std::optional<std::string>>>> resp;

      char const* wire = "*3\r\n+one\r\n_\r\n+two\r\n";

      error_code ec;
      deserialize(wire, adapt2(resp), ec);
      BOOST_TEST_EQ(ec, error_code{});

      BOOST_TEST_EQ(resp.value().value().at(0).value(), "one");
      BOOST_TEST(!resp.value().value().at(1).has_value());
      BOOST_TEST_EQ(resp.value().value().at(2).value(), "two");

   } catch (std::exception const& e) {
      std::cerr << e.what() << std::endl;
      exit(EXIT_FAILURE);
   }
}

void test_check_counter_adapter()
{
   using boost::redis::any_adapter;
   using boost::redis::resp3::parse;
   using boost::redis::resp3::parser;
   using boost::redis::resp3::node_view;
   using boost::system::error_code;

   int init = 0;
   int node = 0;
   int done = 0;

   auto counter_adapter = [&](any_adapter::parse_event ev, node_view const&, error_code&) mutable {
      switch (ev) {
         case any_adapter::parse_event::init: init++; break;
         case any_adapter::parse_event::node: node++; break;
         case any_adapter::parse_event::done: done++; break;
      }
   };

   any_adapter wrapped{any_adapter::impl_t{counter_adapter}};

   error_code ec;
   parser p;

   auto const ret1 = parse(p, RESP3_SET_PART1, wrapped, ec);
   auto const ret2 = parse(p, RESP3_SET_PART1 RESP3_SET_PART2, wrapped, ec);
   auto const ret3 = parse(p, RESP3_SET_PART1 RESP3_SET_PART2 RESP3_SET_PART3, wrapped, ec);
   auto const ret4 = parse(
      p,
      RESP3_SET_PART1 RESP3_SET_PART2 RESP3_SET_PART3 RESP3_SET_PART4,
      wrapped,
      ec);

   BOOST_TEST(!ret1);
   BOOST_TEST(!ret2);
   BOOST_TEST(!ret3);
   BOOST_TEST(ret4);

   BOOST_TEST_EQ(init, 1);
   BOOST_TEST_EQ(node, 7);
   BOOST_TEST_EQ(done, 1);
}

void test_deserialize_insuficient_data()
{
    using container_t = std::vector<std::pair<std::string, std::string>>;
    result<container_t> resp;

    char const* wire = "%4\r\n+key1\r\n+value1\r\n+key2\r\n+value2\r\n";

    error_code ec;
    deserialize(wire, adapt2(resp), ec);
    BOOST_TEST_EQ(ec, error_code{boost::redis::error::incompatible_size});
}

void test_vector_pair_from_resp3_map()
{
    using container_t = std::vector<std::pair<std::string, std::string>>;
    result<container_t> resp;

    char const* wire = "%2\r\n+key1\r\n+value1\r\n+key2\r\n+value2\r\n";

    error_code ec;
    deserialize(wire, adapt2(resp), ec);
    BOOST_TEST_EQ(ec, error_code{});

    container_t const res = {{"key1", "value1"}, {"key2", "value2"}};
    BOOST_TEST(resp.value() == res);
}

void test_vector_pair_from_resp3_map_key_is_null1()
{
    using container_t = std::vector<std::pair<std::optional<std::string>, std::string>>;
    result<container_t> resp;

    char const* wire = "%2\r\n+key1\r\n+value1\r\n_\r\n+value2\r\n";

    error_code ec;
    deserialize(wire, adapt2(resp), ec);
    BOOST_TEST_EQ(ec, error_code{});
    container_t const res = {{"key1", "value1"}, {std::nullopt, "value2"}};
    BOOST_TEST(resp.value() == res);
}

void test_vector_pair_from_resp3_map_key_is_null2()
{
    using container_t = std::vector<std::pair<std::string, std::string>>;
    result<container_t> resp;

    char const* wire = "%2\r\n+key1\r\n+value1\r\n_\r\n+value2\r\n";

    error_code ec;
    deserialize(wire, adapt2(resp), ec);
    BOOST_TEST_EQ(ec, error_code{boost::redis::error::resp3_null});
}

void test_vector_pair_from_resp3_map_value_is_null1()
{
    using container_t = std::vector<std::pair<std::string, std::optional<std::string>>>;
    result<container_t> resp;

    char const* wire = "%2\r\n+key1\r\n+value1\r\n+key2\r\n_\r\n";

    error_code ec;
    deserialize(wire, adapt2(resp), ec);
    BOOST_TEST_EQ(ec, error_code{});
    container_t const res = {{"key1", "value1"}, {"key2", std::nullopt}};
    BOOST_TEST(resp.value() == res);
}

void test_vector_pair_from_resp3_map_value_is_null2()
{
    using container_t = std::vector<std::pair<std::string, std::string>>;
    result<container_t> resp;

    char const* wire = "%2\r\n+key1\r\n+value1\r\n+key2\r\n_\r\n";

    error_code ec;
    deserialize(wire, adapt2(resp), ec);
    BOOST_TEST_EQ(ec, error_code{boost::redis::error::resp3_null});
}

void test_vector_pair_from_resp3_map_key_and_value_are_null()
{
    using container_t = std::vector<std::pair<std::optional<std::string>, std::optional<std::string>>>;
    result<container_t> resp;

    char const* wire = "%2\r\n+key1\r\n+value1\r\n_\r\n_\r\n";

    error_code ec;
    deserialize(wire, adapt2(resp), ec);
    BOOST_TEST_EQ(ec, error_code{});
    container_t const res = {{"key1", "value1"}, {std::nullopt, std::nullopt}};
    BOOST_TEST(resp.value() == res);
}

void test_vector_pair_from_resp3_array()
{
    using container_t = std::vector<std::pair<std::string, std::string>>;
    result<container_t> resp;

    char const* wire = "*4\r\n+key1\r\n+value1\r\n+key2\r\n+value2\r\n";

    error_code ec;
    deserialize(wire, adapt2(resp), ec);
    BOOST_TEST_EQ(ec, boost::redis::error::expects_resp3_map);
}

void test_vector_pair_append()
{
    using container_t = std::vector<std::pair<std::string, std::string>>;
    result<container_t> resp;

    char const* wire1 = "%1\r\n+key1\r\n+value1\r\n";
    char const* wire2 = "%1\r\n+key2\r\n+value2\r\n";
    char const* wire3 = "%1\r\n+key3\r\n+value3\r\n";

    container_t res;
    error_code ec;

    deserialize(wire1, adapt2(resp), ec);
    BOOST_TEST_EQ(ec, error_code{});
    res.push_back({"key1", "value1"});
    BOOST_TEST(resp.value() == res);

    deserialize(wire2, adapt2(resp), ec);
    BOOST_TEST_EQ(ec, error_code{});
    res.push_back({"key2", "value2"});
    BOOST_TEST(resp.value() == res);

    deserialize(wire3, adapt2(resp), ec);
    BOOST_TEST_EQ(ec, error_code{});
    res.push_back({"key3", "value3"});
    BOOST_TEST(resp.value() == res);
}

void test_adapter_int()
{
   {  // from_chars is not used for type::number.
      int res = 0;
      error_code ec;
      resp3::node node{resp3::type::number, 100, 0, "12"};
      boost_redis_from_bulk(res, node, ec);
      BOOST_TEST_EQ(ec, error_code{});
      BOOST_TEST_EQ(res, 100);
   }

   {  // from_chars is used for not type::number.
      int res = 0;
      error_code ec;
      resp3::node node{resp3::type::simple_string, 0, 0, "12"};
      boost_redis_from_bulk(res, node, ec);
      BOOST_TEST_EQ(ec, error_code{});
      BOOST_TEST_EQ(res, 12);
   }

   {  // A negative number can't be assigned into an unsigned var.
      unsigned res = 0;
      error_code ec;
      resp3::node node{resp3::type::number, -10, 0, "12"};
      boost_redis_from_bulk(res, node, ec);
      BOOST_TEST_EQ(ec, error::incompatible_size);
   }

   {  // Error if the value does not fit into the variable.
      int res = 0;
      error_code ec;
      resp3::node node{resp3::type::number, std::uint32_t(-1), 0, ""};
      boost_redis_from_bulk(res, node, ec);
      BOOST_TEST_EQ(ec, error::incompatible_size);
   }

   {  // Error if the value does not fit into the variable.
      int res = 0;
      error_code ec;
      resp3::node node{resp3::type::number, -std::int64_t(std::uint32_t(-1)), 0, ""};
      boost_redis_from_bulk(res, node, ec);
      BOOST_TEST_EQ(ec, error::incompatible_size);
   }
}

}  // namespace

int main()
{
   test_adapter_int();
   test_vector_pair_from_resp3_map_key_and_value_are_null();
   test_vector_pair_from_resp3_map_value_is_null1();
   test_vector_pair_from_resp3_map_value_is_null2();
   test_vector_pair_from_resp3_map_key_is_null1();
   test_vector_pair_from_resp3_map_key_is_null2();
   test_deserialize_insuficient_data();
   test_vector_pair_from_resp3_map();
   test_vector_pair_from_resp3_array();
   test_vector_pair_append();
   test_low_level_sync_sans_io();
   test_issue_210_empty_set();
   test_issue_210_non_empty_set_size_one();
   test_issue_210_non_empty_set_size_two();
   test_issue_210_no_nested();
   test_issue_233_array_with_null();
   test_issue_233_optional_array_with_null();
   test_check_counter_adapter();

   return boost::report_errors();
}
