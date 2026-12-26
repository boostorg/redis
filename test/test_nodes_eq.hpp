
/* Copyright (c) 2018-2025 Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#ifndef BOOST_REDIS_TEST_NODES_EQ_HPP
#define BOOST_REDIS_TEST_NODES_EQ_HPP

#include <boost/redis/resp3/node.hpp>
#include <boost/redis/resp3/type.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/core/span.hpp>

#include "print_node.hpp"

#include <iostream>
#include <ostream>

namespace boost::redis::detail {

inline bool test_nodes_eq(
   span<const resp3::node_view> lhs,
   span<const resp3::node_view> rhs,
   source_location loc = BOOST_CURRENT_LOCATION)
{
   bool ok = BOOST_TEST_ALL_EQ(lhs.begin(), lhs.end(), rhs.begin(), rhs.end());
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
   return ok;
}

inline bool test_nodes_eq(
   span<const resp3::node> lhs,
   span<const resp3::node> rhs,
   source_location loc = BOOST_CURRENT_LOCATION)
{
   bool ok = BOOST_TEST_ALL_EQ(lhs.begin(), lhs.end(), rhs.begin(), rhs.end());
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
   return ok;
}

}  // namespace boost::redis::detail

#endif  // BOOST_REDIS_TEST_SANSIO_UTILS_HPP
