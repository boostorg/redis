/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#ifndef BOOST_REDIS_RESP3_PARSER_HPP
#define BOOST_REDIS_RESP3_PARSER_HPP

#define BOOST_REDIS_USE_EXPERIMENTAL_PARSER

#ifdef BOOST_REDIS_USE_EXPERIMENTAL_PARSER
#include <boost/redis/resp3/experimental/parser.hpp>
#else
#include <boost/redis/resp3/deprecated/parser.hpp>
#endif

namespace boost::redis::resp3 {

#ifdef BOOST_REDIS_USE_EXPERIMENTAL_PARSER
using parser = experimental::parser;
#else
using parser = deprecated::parser;
#endif

// Returns false if more data is needed. If true is returned the
// parser is either done or an error occured, that can be checked on
// ec.
template <class Adapter>
bool parse(parser& p, std::string_view const& msg, Adapter& adapter, system::error_code& ec)
{
   // This if could be avoid with a state machine that jumps into the
   // correct position.
   if (!p.is_parsing())
      adapter.on_init();

   while (!p.done()) {
      auto const res = p.consume(msg, ec);
      if (ec)
         return true;

      if (!res)
         return false;

      adapter.on_node(res.value(), ec);
      if (ec)
         return true;
   }

   adapter.on_done();
   return true;
}

}  // namespace boost::redis::resp3

#endif  // BOOST_REDIS_RESP3_PARSER_HPP
