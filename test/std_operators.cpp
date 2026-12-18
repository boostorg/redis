/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#include "std_operators.hpp"

namespace std
{

std::ostream& operator<<(std::ostream& os, std::string_view const& elem)
{
   os << '"';
   for (auto const c: elem) {
      if (c == '\r') {
         os << "\\r";
      } else if (c == '\n') {
         os << "\\n";
      } else {
         os << c;
      }
   }
   os << '"';

   return os;
}

} // std
