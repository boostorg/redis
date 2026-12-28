/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#ifndef BOOST_REDIS_STD_OPERATORS_HPP
#define BOOST_REDIS_STD_OPERATORS_HPP

#include <boost/redis/response.hpp>

#include <array>
#include <deque>
#include <list>
#include <string>
#include <string_view>
#include <vector>
#include <set>
#include <map>
#include <iostream>
#include <optional>
#include <unordered_map>
#include <unordered_set>

#include "sansio_utils.hpp"

namespace boost::redis
{

template <class Container>
std::ostream& print_container(std::ostream& os, Container const& cont)
{
   if (cont.empty()) {
      os << "{}";
      return os;
   }

   auto begin = cont.begin();
   auto end = cont.end();

   os << "{";

   while (begin != end) {
      auto tmp = begin; // Workaround to deal with forward iterators only.
      if (++tmp == end)
         break;

      os << *begin << ", ";
      ++begin;
   }

   os << *begin << "}";
   return os;
}

} // boost::redis

namespace std
{

std::ostream& operator<<(std::ostream& os, std::string_view const& elem);

template <class T, class Allocator>
std::ostream& operator<<(std::ostream& os, std::vector<T, Allocator> const& v)
{
   return boost::redis::print_container(os, v);
}

template <class T, class Allocator>
std::ostream& operator<<(std::ostream& os, std::list<T, Allocator> const& v)
{
   return boost::redis::print_container(os, v);
}

template <class T, class Allocator>
std::ostream& operator<<(std::ostream& os, std::deque<T, Allocator> const& v)
{
   return boost::redis::print_container(os, v);
}

template <class T, std::size_t N>
std::ostream& operator<<(std::ostream& os, std::array<T, N> const& v)
{
   return boost::redis::print_container(os, v);
}

template <class Value>
std::ostream& operator<<(std::ostream& os, std::optional<Value> const& opt)
{
   if (opt)
      os << *opt;
   else
      os << "null";

   return os;
}

template <class Key, class Value>
std::ostream& operator<<(std::ostream& os, std::pair<Key, Value> const& p)
{
   os << "{" << p.first << ", " << p.second << "}";
   return os;
}

template <class Key, class Value, class Compare, class Allocator>
std::ostream& operator<<(std::ostream& os, std::map<Key, Value, Compare, Allocator> const& m)
{
   return boost::redis::print_container(os, m);
}

template <class Key, class Compare, class Allocator>
std::ostream& operator<<(std::ostream& os, std::set<Key, Compare, Allocator> const& m)
{
   return boost::redis::print_container(os, m);
}

template <class Key, class Compare, class Allocator>
std::ostream& operator<<(std::ostream& os, std::multiset<Key, Compare, Allocator> const& m)
{
   return boost::redis::print_container(os, m);
}

template <class Key, class Hash, class KeyEqual, class Allocator>
std::ostream& operator<<(
   std::ostream& os,
   std::unordered_set<Key, Hash, KeyEqual, Allocator> const& m)
{
   return boost::redis::print_container(os, m);
}

template <class Key, class Hash, class KeyEqual, class Allocator>
std::ostream& operator<<(
   std::ostream& os,
   std::unordered_multiset<Key, Hash, KeyEqual, Allocator> const& m)
{
   return boost::redis::print_container(os, m);
}

template <class Key, class Value, class Compare, class Allocator>
std::ostream& operator<<(std::ostream& os, std::multimap<Key, Value, Compare, Allocator> const& m)
{
   return boost::redis::print_container(os, m);
}

template <class Key, class Value, class Hash, class KeyEqual, class Allocator>
std::ostream& operator<<(
   std::ostream& os,
   std::unordered_multimap<Key, Value, Hash, KeyEqual, Allocator> const& m)
{
   return boost::redis::print_container(os, m);
}

template <class Key, class Value, class Hash, class KeyEqual, class Allocator>
std::ostream& operator<<(
   std::ostream& os,
   std::unordered_map<Key, Value, Hash, KeyEqual, Allocator> const& m)
{
   return boost::redis::print_container(os, m);
}

template <class Value>
std::ostream& operator<<(std::ostream& os, boost::redis::response<Value> const& resp)
{
   if (std::get<0>(resp).has_value()) {
      os << std::get<0>(resp).value();
   } else {
      os << std::get<0>(resp).error();
   }

   return os;
}

} // std

#endif  // BOOST_REDIS_STD_OPERATORS_HPP
