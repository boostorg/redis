
/* Copyright (c) 2018-2025 Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#ifndef BOOST_REDIS_TEST_PRINT_NODE_HPP
#define BOOST_REDIS_TEST_PRINT_NODE_HPP

#include <boost/redis/resp3/node.hpp>
#include <boost/redis/resp3/type.hpp>

#include <ostream>
#include <type_traits>

namespace boost::redis::resp3 {

// Allow comparisons between nodes of different types
template <class S1, class S2, class = std::enable_if_t<!std::is_same_v<S1, S2>>>
bool operator==(basic_node<S1> const& a, basic_node<S2> const& b)
{
   // clang-format off
   return a.aggregate_size == b.aggregate_size
       && a.depth == b.depth
       && a.data_type == b.data_type
       && a.value == b.value;
   // clang-format on
};

template <class String>
std::ostream& operator<<(std::ostream& os, basic_node<String> const& nd)
{
   // clang-format off
   return os << "node{"
             << to_string(nd.data_type) << ", "
             << nd.aggregate_size << ", "
             << nd.depth << ", "
             << nd.value
             << "}";
   // clang-format on
}

}  // namespace boost::redis::resp3

#endif  // BOOST_REDIS_TEST_SANSIO_UTILS_HPP
