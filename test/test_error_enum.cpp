/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#include <boost/redis/error.hpp>

#include <boost/core/lightweight_test.hpp>

#include <iostream>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>

using namespace std::string_view_literals;

namespace {

constexpr auto unknown_msg = "Unknown Boost.Redis error."sv;

void check_value(boost::redis::error ev)
{
   bool ok = true;

   // We can convert them to error codes
   auto const ec = boost::redis::make_error_code(ev);

   // The category is the one we expect
   auto const& cat = ec.category();
   ok &= BOOST_TEST_CSTR_EQ(ec.category().name(), "boost.redis");

   // We produce a non-empty, non-default message for known error codes
   ok &= BOOST_TEST_NOT(ec.message().empty());
   ok &= BOOST_TEST_NE(ec.message(), unknown_msg);

   // Category comparisons work as expected
   using underlying_t = std::underlying_type<boost::redis::error>::type;
   ok &= BOOST_TEST(cat.equivalent(
      static_cast<underlying_t>(ev),
      ec.category().default_error_condition(static_cast<underlying_t>(ev))));
   ok &= BOOST_TEST(cat.equivalent(ec, static_cast<underlying_t>(ev)));

   // We can construct a std::error_code from the value
   std::error_code std_ec{ev};
   ok &= BOOST_TEST_EQ(std_ec, ec);

   // We can construct a boost::system::error_code from the value
   boost::system::error_code sys_ec{ev};
   ok &= BOOST_TEST_EQ(sys_ec, ec);

   if (!ok)
      std::cerr << "  Failure occurred with ev = " << static_cast<underlying_t>(ev) << std::endl;
}

void test_error_values()
{
   check_value(boost::redis::error::invalid_data_type);
   check_value(boost::redis::error::not_a_number);
   check_value(boost::redis::error::exceeeds_max_nested_depth);
   check_value(boost::redis::error::unexpected_bool_value);
   check_value(boost::redis::error::empty_field);
   check_value(boost::redis::error::expects_resp3_simple_type);
   check_value(boost::redis::error::expects_resp3_aggregate);
   check_value(boost::redis::error::expects_resp3_map);
   check_value(boost::redis::error::expects_resp3_set);
   check_value(boost::redis::error::nested_aggregate_not_supported);
   check_value(boost::redis::error::resp3_simple_error);
   check_value(boost::redis::error::resp3_blob_error);
   check_value(boost::redis::error::incompatible_size);
   check_value(boost::redis::error::not_a_double);
   check_value(boost::redis::error::resp3_null);
   check_value(boost::redis::error::not_connected);
   check_value(boost::redis::error::resolve_timeout);
   check_value(boost::redis::error::connect_timeout);
   check_value(boost::redis::error::pong_timeout);
   check_value(boost::redis::error::ssl_handshake_timeout);
   check_value(boost::redis::error::sync_receive_push_failed);
   check_value(boost::redis::error::incompatible_node_depth);
   check_value(boost::redis::error::resp3_hello);
   check_value(boost::redis::error::unix_sockets_unsupported);
   check_value(boost::redis::error::unix_sockets_ssl_unsupported);
   check_value(boost::redis::error::exceeds_maximum_read_buffer_size);
   check_value(boost::redis::error::write_timeout);
   check_value(boost::redis::error::sentinel_unix_sockets_unsupported);
   check_value(boost::redis::error::sentinel_resolve_failed);
   check_value(boost::redis::error::role_check_failed);
   check_value(boost::redis::error::expects_resp3_string);
   check_value(boost::redis::error::expects_resp3_array);
   check_value(boost::redis::error::already_running);
}

// An unknown code doesn't cause UB
void test_unknown_error_value()
{
   auto known_ec = make_error_code(boost::redis::error::expects_resp3_array);
   const boost::system::error_code ec{9876, known_ec.category()};
   BOOST_TEST_EQ(ec.message(), unknown_msg);
}

}  // namespace

int main()
{
   test_error_values();
   test_unknown_error_value();

   return boost::report_errors();
}
