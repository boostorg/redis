/* Copyright (c) 2025 Ruben Perez Hidalgo (rubenperez038 at gmail dot com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#include <boost/redis/adapter/result.hpp>
#include <boost/redis/connection.hpp>
#include <boost/redis/ignore.hpp>
#include <boost/redis/request.hpp>
#include <boost/redis/resp3/flat_tree.hpp>
#include <boost/redis/resp3/node.hpp>
#include <boost/redis/resp3/type.hpp>
#include <boost/redis/response.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/system/error_code.hpp>

#include "common.hpp"
#include "print_node.hpp"
#include "std_operators.hpp"

#include <cstddef>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

// Smoke tests for the main adapter types, against a real server.
// They check that each kind of adapter works end to end.
// Detailed coverage lives in the test_adapters_xyz unit tests.

namespace net = boost::asio;
using namespace boost::redis;
using adapter::result;
using boost::system::error_code;
using resp3::flat_tree;
using resp3::node_view;
using resp3::type;

namespace {

// Executes a request against the server and checks that it succeeds
template <class Response>
void exec_request(
   request const& req,
   Response& resp,
   boost::source_location loc = BOOST_CURRENT_LOCATION)
{
   net::io_context ioc;
   auto conn = std::make_shared<connection>(ioc);
   run(conn);

   bool finished = false;
   bool ok = true;

   conn->async_exec(req, resp, [&](error_code ec, std::size_t) {
      finished = true;
      ok &= BOOST_TEST_EQ(ec, error_code());
      conn->cancel();
   });

   ioc.run_for(test_timeout);
   ok &= BOOST_TEST(finished);

   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

// Scalars: numbers, strings, booleans, doubles and optionals.
// Values stored as strings in the server can be converted
void test_scalars()
{
   request req;
   req.push("SET", "adapters:int", 42);
   req.push("SET", "adapters:double", "4.12");
   req.push("SET", "adapters:bool", "t");
   req.push("DEL", "adapters:missing");
   req.push("GET", "adapters:int");
   req.push("GET", "adapters:int");
   req.push("INCRBY", "adapters:int", 0);  // a RESP3 number
   req.push("GET", "adapters:double");
   req.push("GET", "adapters:bool");
   req.push("GET", "adapters:int");
   req.push("GET", "adapters:missing");

   response<
      ignore_t,                    // SET
      ignore_t,                    // SET
      ignore_t,                    // SET
      ignore_t,                    // DEL
      int,                         // GET
      std::string,                 // GET
      long long,                   // INCRBY
      double,                      // GET
      bool,                        // GET
      std::optional<std::string>,  // GET
      std::optional<std::string>   // GET
      >
      resp;

   exec_request(req, resp);

   BOOST_TEST_EQ(std::get<4>(resp), result<int>(42));
   BOOST_TEST_EQ(std::get<5>(resp), result<std::string>("42"));
   BOOST_TEST_EQ(std::get<6>(resp), result<long long>(42));
   BOOST_TEST_EQ(std::get<7>(resp), result<double>(4.12));
   BOOST_TEST_EQ(std::get<8>(resp), result<bool>(true));
   BOOST_TEST_EQ(std::get<9>(resp), result<std::optional<std::string>>("42"));
   BOOST_TEST_EQ(std::get<10>(resp), result<std::optional<std::string>>(std::nullopt));
}

// Aggregates: arrays, sets and maps
void test_aggregates()
{
   request req;
   req.push("DEL", "adapters:list", "adapters:set", "adapters:hash", "adapters:missing");
   req.push("RPUSH", "adapters:list", "a", "b", "c");
   req.push("SADD", "adapters:set", "x", "y");
   req.push("HSET", "adapters:hash", "k1", "v1", "k2", "v2");
   req.push("SET", "adapters:str", "hello");
   req.push("LRANGE", "adapters:list", 0, -1);
   req.push("SMEMBERS", "adapters:set");
   req.push("HGETALL", "adapters:hash");
   req.push("MGET", "adapters:str", "adapters:missing");

   response<
      ignore_t,                                 // DEL
      ignore_t,                                 // RPUSH
      ignore_t,                                 // SADD
      ignore_t,                                 // HSET
      ignore_t,                                 // SET
      std::vector<std::string>,                 // LRANGE
      std::set<std::string>,                    // SMEMBERS
      std::map<std::string, std::string>,       // HGETALL
      std::vector<std::optional<std::string>>   // MGET
      >
      resp;

   exec_request(req, resp);

   BOOST_TEST_EQ(std::get<5>(resp), result<std::vector<std::string>>({"a", "b", "c"}));
   BOOST_TEST_EQ(std::get<6>(resp), result<std::set<std::string>>(std::set<std::string>{"x", "y"}));
   BOOST_TEST_EQ(
      std::get<7>(resp),
      (result<std::map<std::string, std::string>>({
         {"k1", "v1"},
         {"k2", "v2"}
   })));
   BOOST_TEST_EQ(
      std::get<8>(resp),
      result<std::vector<std::optional<std::string>>>({"hello", std::nullopt}));
}

// Transactions: response<response<...>> holds the result of each command in EXEC
void test_transaction()
{
   request req;
   req.push("MULTI");
   req.push("SET", "adapters:tx", 10);
   req.push("INCRBY", "adapters:tx", 5);
   req.push("GET", "adapters:tx");
   req.push("DEL", "adapters:txlist");
   req.push("RPUSH", "adapters:txlist", "a", "b");
   req.push("LRANGE", "adapters:txlist", 0, -1);
   req.push("EXEC");

   response<
      ignore_t,  // MULTI
      ignore_t,  // QUEUED
      ignore_t,  // QUEUED
      ignore_t,  // QUEUED
      ignore_t,  // QUEUED
      ignore_t,  // QUEUED
      ignore_t,  // QUEUED
      response<std::string, int, int, ignore_t, int, std::vector<std::string>>  // EXEC
      >
      resp;

   exec_request(req, resp);

   auto const& exec = std::get<7>(resp);
   if (!BOOST_TEST(exec.has_value()))
      return;
   auto const& [c0, c1, c2, c3, c4, c5] = *exec;
   BOOST_TEST_EQ(c0, result<std::string>("OK"));
   BOOST_TEST_EQ(c1, result<int>(15));
   BOOST_TEST_EQ(c2, result<int>(15));
   BOOST_TEST(c3.has_value());
   BOOST_TEST_EQ(c4, result<int>(2));
   BOOST_TEST_EQ(c5, result<std::vector<std::string>>(std::vector<std::string>{"a", "b"}));
}

// Generic responses store the nodes for all the commands in the request
void setup_generic_request(request& req)
{
   req.push("SET", "adapters:k1", "v1");
   req.push("SET", "adapters:k2", "v2");
   req.push("MGET", "adapters:k1", "adapters:k2");
}

std::vector<node_view> const generic_expected_nodes{
   {type::simple_string, 0u, 0u, "OK"},
   {type::simple_string, 0u, 0u, "OK"},
   {type::array,         2u, 0u, ""  },
   {type::blob_string,   0u, 1u, "v1"},
   {type::blob_string,   0u, 1u, "v2"},
};

void test_generic_response()
{
   request req;
   setup_generic_request(req);
   generic_response resp;

   exec_request(req, resp);

   if (BOOST_TEST(resp.has_value())) {
      BOOST_TEST_ALL_EQ(
         resp->begin(),
         resp->end(),
         generic_expected_nodes.begin(),
         generic_expected_nodes.end());
   }
}

void test_generic_flat_response()
{
   request req;
   setup_generic_request(req);
   generic_flat_response resp;

   exec_request(req, resp);

   if (BOOST_TEST(resp.has_value())) {
      BOOST_TEST_ALL_EQ(
         resp->begin(),
         resp->end(),
         generic_expected_nodes.begin(),
         generic_expected_nodes.end());
      BOOST_TEST_EQ(resp->get_total_msgs(), 3u);
   }
}

void test_flat_tree()
{
   request req;
   setup_generic_request(req);
   flat_tree resp;

   exec_request(req, resp);

   BOOST_TEST_ALL_EQ(
      resp.begin(),
      resp.end(),
      generic_expected_nodes.begin(),
      generic_expected_nodes.end());
   BOOST_TEST_EQ(resp.get_total_msgs(), 3u);
}

}  // namespace

int main()
{
   test_scalars();
   test_aggregates();
   test_transaction();
   test_generic_response();
   test_generic_flat_response();
   test_flat_tree();

   return boost::report_errors();
}
