//
// Copyright (c) 2026 Marcelo Zimbres Silva (mzimbres@gmail.com),
// Ruben Perez Hidalgo (rubenperez038 at gmail dot com)
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE_1_0.txt or copy at http://www.boost.org/LICENSE_1_0.txt)
//

#ifndef BOOST_REDIS_TEST_ADAPTER_UTILS_HPP
#define BOOST_REDIS_TEST_ADAPTER_UTILS_HPP

// Utilities shared by the test_adapters_xyz tests

#include <boost/redis/adapter/adapt.hpp>
#include <boost/redis/adapter/result.hpp>
#include <boost/redis/resp3/node.hpp>
#include <boost/redis/resp3/parser.hpp>
#include <boost/redis/resp3/type.hpp>
#include <boost/redis/response.hpp>

#include <boost/assert/source_location.hpp>
#include <boost/core/lightweight_test.hpp>
#include <boost/system/error_code.hpp>

#include "sansio_utils.hpp"
#include "std_operators.hpp"

#include <cstddef>
#include <functional>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>

namespace boost::redis::test {

// Parses a single RESP3 message into the given object
template <class T>
system::error_code do_parse(std::string_view from, T& into)
{
   // Some types (e.g. ignore_t, trees) are not found by ADL,
   // so make the library's overloads visible, too
   using adapter::boost_redis_adapt;

   resp3::parser p;
   system::error_code ec;
   auto adapter = boost_redis_adapt(into);
   bool done = resp3::parse(p, from, adapter, ec);
   if (!done)
      return std::make_error_code(std::errc::bad_message);
   if (ec)
      return ec;
   return {};
}

// Checks that parsing input into a response<T> succeeds and yields the expected value
template <class T>
void parse_and_check(
   std::string_view input,
   T expected,
   source_location loc = BOOST_CURRENT_LOCATION)
{
   response<T> value;
   bool ok = true;
   ok &= BOOST_TEST_EQ(do_parse(input, value), system::error_code());
   ok &= BOOST_TEST_EQ(value, response<T>{std::move(expected)});
   if (!ok)
      std::cerr << "  Called from " << loc << std::endl;
}

// Checks that parsing input into a response<T> fails with the expected error code
template <class T>
void check_parse_error(
   std::string_view input,
   system::error_code expected,
   source_location loc = BOOST_CURRENT_LOCATION)
{
   response<T> value;
   if (!BOOST_TEST_EQ(do_parse(input, value), expected))
      std::cerr << "  Called from " << loc << std::endl;
}

// Checks that a result contains the expected error
template <class T>
bool check_error(adapter::result<T> const& r, adapter::error const& expected)
{
   return BOOST_TEST(r.has_error()) && BOOST_TEST_EQ(r.error(), expected);
}

// A user-defined type, to check that adapters use the boost_redis_from_bulk customization point.
// Records the node it was parsed from, to check what boost_redis_from_bulk gets passed
struct custom_value {
   resp3::type data_type{resp3::type::invalid};
   std::string value;

   friend bool operator==(custom_value const& lhs, custom_value const& rhs) noexcept
   {
      return lhs.data_type == rhs.data_type && lhs.value == rhs.value;
   }
   friend bool operator<(custom_value const& lhs, custom_value const& rhs) noexcept
   {
      return std::tie(lhs.data_type, lhs.value) < std::tie(rhs.data_type, rhs.value);
   }
   friend std::ostream& operator<<(std::ostream& os, custom_value const& v)
   {
      return os << "custom_value{" << v.data_type << ", " << v.value << "}";
   }
};

// The error code reported by boost_redis_from_bulk when the node's value is "error"
inline const system::error_code custom_error = std::make_error_code(std::errc::invalid_argument);

inline void boost_redis_from_bulk(
   custom_value& to,
   resp3::node_view const& node,
   system::error_code& ec)
{
   if (node.value == "error") {
      ec = custom_error;
      return;
   }
   to.data_type = node.data_type;
   to.value = node.value;
}

// A minimal allocator, to check that containers with custom allocators are supported.
// Doesn't inherit from std::allocator<T> on purpose: in C++17, std::allocator<T>::rebind
// would be inherited, causing rebinds to yield std::allocator<U> rather than custom_allocator<U>.
template <class T>
struct custom_allocator {
   using value_type = T;

   custom_allocator() = default;
   template <class U>
   custom_allocator(custom_allocator<U> const&) noexcept
   { }

   T* allocate(std::size_t n) { return std::allocator<T>{}.allocate(n); }
   void deallocate(T* p, std::size_t n) noexcept { std::allocator<T>{}.deallocate(p, n); }

   friend bool operator==(custom_allocator, custom_allocator) noexcept { return true; }
   friend bool operator!=(custom_allocator, custom_allocator) noexcept { return false; }
};

// Custom hash and equality functions, to check that unordered containers using them are supported
struct custom_hash : std::hash<int> { };

struct custom_equal : std::equal_to<> { };

}  // namespace boost::redis::test

namespace std {

template <>
struct hash<boost::redis::test::custom_value> {
   std::size_t operator()(boost::redis::test::custom_value const& v) const noexcept
   {
      return std::hash<std::string>{}(v.value) ^
             (std::hash<int>{}(static_cast<int>(v.data_type)) << 1u);
   }
};

}  // namespace std

#endif  // BOOST_REDIS_TEST_ADAPTER_UTILS_HPP
