/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#include <boost/redis/error.hpp>

#include <boost/core/lightweight_test.hpp>

#include <iostream>
#include <string>
#include <system_error>
#include <type_traits>

namespace {

void check_error(boost::redis::error ev)
{
   bool ok = true;

   // We can convert them to error codes
   auto const ec = boost::redis::make_error_code(ev);

   // The category is the one we expect
   auto const& cat = ec.category();
   ok &= BOOST_TEST_CSTR_EQ(ec.category().name(), "boost.redis");

   // We produce a non-empty message for known error codes
   ok &= BOOST_TEST_NOT(ec.message().empty());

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

void test_cover_error()
{
   check_error(boost::redis::error::invalid_data_type);
   check_error(boost::redis::error::not_a_number);
   check_error(boost::redis::error::exceeeds_max_nested_depth);
   check_error(boost::redis::error::unexpected_bool_value);
   check_error(boost::redis::error::empty_field);
   check_error(boost::redis::error::expects_resp3_simple_type);
   check_error(boost::redis::error::expects_resp3_aggregate);
   check_error(boost::redis::error::expects_resp3_map);
   check_error(boost::redis::error::expects_resp3_set);
   check_error(boost::redis::error::nested_aggregate_not_supported);
   check_error(boost::redis::error::resp3_simple_error);
   check_error(boost::redis::error::resp3_blob_error);
   check_error(boost::redis::error::incompatible_size);
   check_error(boost::redis::error::not_a_double);
   check_error(boost::redis::error::resp3_null);
   check_error(boost::redis::error::not_connected);
   check_error(boost::redis::error::resolve_timeout);
   check_error(boost::redis::error::connect_timeout);
   check_error(boost::redis::error::pong_timeout);
   check_error(boost::redis::error::ssl_handshake_timeout);
   check_error(boost::redis::error::sync_receive_push_failed);
   check_error(boost::redis::error::incompatible_node_depth);
   check_error(boost::redis::error::resp3_hello);
   check_error(boost::redis::error::exceeds_maximum_read_buffer_size);
   check_error(boost::redis::error::write_timeout);
   check_error(boost::redis::error::sentinel_unix_sockets_unsupported);
   check_error(boost::redis::error::sentinel_resolve_failed);
   check_error(boost::redis::error::role_check_failed);
   check_error(boost::redis::error::expects_resp3_string);
   check_error(boost::redis::error::expects_resp3_array);
}

}  // namespace

int main()
{
   test_cover_error();

   return boost::report_errors();
}
