/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */
// clang-format off

#include <boost/redis/error.hpp>
#include <boost/redis/resp3/node.hpp>
#include <boost/redis/resp3/type.hpp>
#include <boost/redis/resp3/parser.hpp>

#include <boost/core/lightweight_test.hpp>

#include <iostream>
#include <string>
#include <vector>

#include "print_node.hpp"
#include "sansio_utils.hpp"
#include "std_operators.hpp"

using namespace boost::redis;

using boost::redis::error;
using boost::redis::resp3::parser;
using boost::system::error_code;
using resp3::node;
using resp3::type;
using resp3::node_view;
using resp3::parse;

namespace resp3 = boost::redis::resp3;

namespace {

// Adapter that just stores the nodes it receives.
struct node_receiver {
   std::vector<node_view> nodes_;
   void on_init() { }
   void on_done() { }
   void on_node(resp3::node_view const& nd, error_code&)
   {
      nodes_.push_back(nd);
   }
};

struct test_data_elem {
   // Store parts of a complete resp3 message e.g.
   //
   //   ":12" "34" "\r\n"
   std::vector<std::string_view> parts;

   // The sequence of nodes that parse() is expected to push into the adapter.
   std::vector<node_view> expected;

   // Expected error if any.
   error_code ec;
};

void check_resp3_to_nodes(test_data_elem const& data)
{
   error_code ec;
   node_receiver recv;
   parser p;

   auto iter = data.parts.begin();
   std::string msg;

   // Passes the message parts to the adapter until parse() returns true i.e.
   // it is either done or an error ocurrs.
   for (;;) {
      BOOST_ASSERT(iter != data.parts.end());

      // Temporary: The current parser requires the whole string to be
      // available in the buffer until parsing is complete. This can be dropped
      // once the incremental parsing is implemented i.e. pass the parts
      // directly to the parse function.
      msg += *iter++;

      if (parse(p, msg, recv, ec))
         break;

      BOOST_ASSERT(!ec);
   }

   // Checks whether the input message resulted in the expected sequence of
   // nodes.
   auto const res1 = BOOST_TEST_EQ(ec, data.ec);
   auto const res2 =
      BOOST_TEST_ALL_EQ(
         recv.nodes_.begin(),
         recv.nodes_.end(),
         data.expected.begin(),
         data.expected.end()
      );

   if (!res1 || !res2) {
      std::cout << "Failed on input: " << data.parts << std::endl;
   }
}

std::vector<test_data_elem> const test_data
{ 
// type::verbatim_string

  { {{"=15\r\ntxt:Some string\r\n"}}
  , {{type::verbatim_string, 0, 0, "txt:Some string"}}
  , {}
  }

, { {{"=0\r\n\r\n"}}
  , {{type::verbatim_string, 0, 0, ""}}
  , {}
  }

// type::big_number

, { {{"(\r\n"}}
  , {}
  , {error::empty_field}
  }

, { {{"(3492890328409238509324850943850943825024385\r\n"}}
  , { {resp3::type::big_number, 0UL, 0UL, "3492890328409238509324850943850943825024385"} }
  , {}
  }

// type::array

, { { {"*2\r\n$5\r\nhello\r\n:\r\n"}}
  , { {type::array,       2, 0,      ""}
    , {type::blob_string, 0, 1, "hello"}}
  , {error::empty_field}
  }

// type::doublean

, { { {",inf\r\n"}}
  , { {type::doublean, 0, 0, "inf"}}
  , {}
  }

, { { {",-inf\r\n"}}
  , { {type::doublean, 0, 0, "-inf"}}
  , {}
  }

// type::number

, { { {":42\r\n"}}
  , { {type::number, 0, 0, "42"}}
  , {}
  }

, { { {":+42\r\n"}}
  , { {type::number, 0, 0, "+42"}}
  , {}
  }

, { {{":\r\n"}}
  , {}
  , {error::empty_field}
  }

// Bug: The parser should report this is not a number.
, { {{":42d9\r\n"}}
  , { {type::number, 0, 0, "42d9"}}
  , {}
  }

, { { {":-42\r\n"}}
  , { {type::number, 0, 0, "-42"}}
  , {}
  }

, { {{":1234"}, {"56789\r\n"}}
  , { {type::number, 0, 0, "123456789"}}
  , {}
  }

// type::streamed_string_part

, { { {";5\r\n12345\r\n"}}
  , { {type::streamed_string_part, 0, 0, "12345"} }
  , {}
  }

// type::blob_string

, { {{"$0\r\n\r\n"}}
  , { {type::blob_string, 0, 0, ""}}
  , {}
  }

, { {{"$0\r"}, {"\n\r"}, {"\n"}}
  , { {type::blob_string, 0, 0, ""} }
  , {}
  }

, { {{"$11\r\nhello"}, {" world\r\n<ignore>"}}
  , { {type::blob_string, 0, 0,  "hello world"} }
  , {}
  }

, { { {"$11\r\nhello world\r\n<ignore>"}}
  , { {type::blob_string, 0, 0, "hello world"}}
  , {}
  }

, { {{"$11\r\nboos"}, {"t.redi"}, {"s\r\n"}}
  , { {type::blob_string, 0, 0,   "boost.redis"} }
  , {}
  }

, { {{"$5\r\nboost\r"}, {"\n<ignore>"}}
  , { {type::blob_string, 0, 0, "boost"} }
  , {}
  }

, { {{"$1"}, {"4\r"}, {"\n"}, {"aaaaaaaaaaaaaa\r\n"}}
  , { {type::blob_string,  0, 0, "aaaaaaaaaaaaaa"} }
  , {}
  }

// type::boolean

, { { {"#t\r\n"}}
  , { {type::boolean, 0, 0, "t"}}
  , {}
  }

, { { {"#f\r\n"} }
  , { {type::boolean, 0, 0, "f"}}
  , {}
  }

, { {{"#11\r\n"}}
  , {}
  , {error::unexpected_bool_value}
  }

, { {{"#u\r\n"}}
  , {}
  , {error::unexpected_bool_value}
  }

, { {{"#\r\n"}}
  , {}
  , {error::empty_field}
  }

// type::null

, { {{"_\r\n"}}
  , { {type::null, 0, 0, ""}}
  , {}
  }

, { {{"_"}, {"\r\n"}}
  , { {type::null, 0, 0, ""}}
  , {}
  }

, { {{"_"}, {"\r"}, {"\n"}}
  , { {type::null, 0, 0, ""}}
  , {}
  }

// type::blob_error

, { {{"!21\r\nSYNTAX invalid syntax\r\n"}}
  , { {type::blob_error, 0, 0, "SYNTAX invalid syntax"} }
  , { }
  }

, { {{"!0\r\n\r\n"}}
  , { {type::blob_error, 0, 0, ""}}
  , {}
  }

// type::simple_error

, { {{"-abcd\n\r\n"}}
  , { {type::simple_error, 0, 0, "abcd\n"} }
  , { }
  }

, { { {"-\r\n"}}
  , { {type::simple_error, 0, 0, ""} }
  , {}
  }

// type::simple_string

, { {{"+abcd\n\r\n"}}
  , { {type::simple_string, 0, 0, "abcd\n"} }
  , { }
  }

, { {{"+ab\rd\nefg\r\n"}}
  , { {type::simple_string, 0, 0, "ab\rd\nefg"} }
  , {}
  }

, { {{"+abcdefg\r"}, {"\n"}}
  , { {type::simple_string,   0, 0, "abcdefg"} }
  , {}
  }

, { {{"+ab\r"}, {"cd\r\n"}}
  , { {type::simple_string, 0, 0, "ab\rcd"} } // BUG (known), should be ab\r.
  , {}
  }

// type::set

, { {{"~2\r\n+one\r\n:42\r\n"}}
  , { {          type::set, 2, 0,    ""}
    , {type::simple_string, 0, 1, "one"}
    , {       type::number, 0, 1,  "42"} }
  , {}
  }

, { {{"~2\r\n~2\r\n+one\r\n:42\r\n:42\r\n"}}
  , { {          type::set, 2, 0,    ""}
    , {          type::set, 2, 1,    ""}
    , {type::simple_string, 0, 2, "one"}
    , {       type::number, 0, 2,  "42"}
    , {       type::number, 0, 1,  "42"} }
  , {}
  }

, { {{"~1\r\n~1\r\n~1\r\n~1\r\n~1\r\n~1\r\n+one\r\n"}}
  , { { type::set,  1, 0,    ""}
    , { type::set,  1, 1,    ""}
    , { type::set,  1, 2,    ""}
    , { type::set,  1, 3,    ""}
    , { type::set,  1, 4,    ""}}
  , {error::exceeeds_max_nested_depth} 
  }

// type::map

, { { {"%2\r\n+"}, {"a"}, {"b\r\n+cd\r\n+ef\r\n+gh\r\n"}}
  , { {type::map,            2, 0,     ""}
    , {type::simple_string,  0, 1,   "ab"}
    , {type::simple_string,  0, 1,   "cd"}
    , {type::simple_string,  0, 1,   "ef"}
    , {type::simple_string,  0, 1,   "gh"}}
  , {}
  }

, { { {"%2\r\n+key1\r\n+value1\r\n+key2\r\n+value2\r\n"}}
  , { {type::map,            2, 0,       ""}
    , {type::simple_string,  0, 1,   "key1"}
    , {type::simple_string,  0, 1, "value1"}
    , {type::simple_string,  0, 1,   "key2"}
    , {type::simple_string,  0, 1, "value2"} }
  , {}
  }

, { { {"%0\r\n"}}
  , { {type::map, 0, 0, ""} }
  , {}
  }

, { { {"%foo\r\n"}}
  , { }
  , {error::not_a_number}
  }

// Miscelaneous

, { { {"*2\r\n%1\r\n$4\r\nname\r\n$4\r\nabcd\r\n%1\r\n$4\r\nname\r\n$4\r\nefgh\r\n"}}
  , { {type::array,        2, 0,     ""}
    , {type::map,          1, 1,       ""}
    , {type::blob_string,  0, 2,   "name"}
    , {type::blob_string,  0, 2,   "abcd"}
    , {type::map,          1, 1,       ""}
    , {type::blob_string,  0, 2,   "name"}
    , {type::blob_string,  0, 2,   "efgh"} }
  , {}
  }
};


#define S01a  "#11\r\n"
#define S01b  "#f\r\n"
#define S01c  "#t\r\n"
#define S01d  "#\r\n"

#define S02a  "$?\r\n;0\r\n"
#define S02b  "$?\r\n;4\r\nHell\r\n;5\r\no wor\r\n;1\r\nd\r\n;0\r\n"
#define S02c  "$?\r\n;b\r\nHell\r\n;5\r\no wor\r\n;1\r\nd\r\n;0\r\n"
#define S02d  "$?\r\n;d\r\nHell\r\n;5\r\no wor\r\n;1\r\nd\r\n;0\r\n"

#define S03a  "%11\r\n"
#define S03b  "%4\r\n$4\r\nkey1\r\n$6\r\nvalue1\r\n$4\r\nkey2\r\n$6\r\nvalue2\r\n$4\r\nkey3\r\n$6\r\nvalue3\r\n$4\r\nkey3\r\n$6\r\nvalue3\r\n"
#define S03c  "%0\r\n"
#define S03d  "%rt\r\n$4\r\nkey1\r\n$6\r\nvalue1\r\n$4\r\nkey2\r\n$6\r\nvalue2\r\n"

#define S04a  "*1\r\n:11\r\n"
#define S04b  "*3\r\n$2\r\n11\r\n$2\r\n22\r\n$1\r\n3\r\n"
#define S04c  "*1\r\n" S03b
#define S04d  "*1\r\n" S09a
#define S04e  "*3\r\n$2\r\n11\r\n$2\r\n22\r\n$1\r\n3\r\n"
#define S04f  "*1\r\n*1\r\n$2\r\nab\r\n"
#define S04g  "*1\r\n*1\r\n*1\r\n*1\r\n*1\r\n*1\r\na\r\n"
#define S04h  "*0\r\n"
#define S04i  "*3\r\n$2\r\n11\r\n$2\r\n22\r\n$1\r\n3\r\n"

#define S05b  ":11\r\n"
#define s05c  ":3\r\n"
#define S05d  ":adf\r\n"
#define S05e  ":\r\n"

#define S06a  "_\r\n"

#define S07a  ">4\r\n+pubsub\r\n+message\r\n+some-channel\r\n+some message\r\n"
#define S07b  ">0\r\n"

#define S08a  "|1\r\n+key-popularity\r\n%2\r\n$1\r\na\r\n,0.1923\r\n$1\r\nb\r\n,0.0012\r\n"
#define S08b  "|0\r\n"

#define S09a  "~6\r\n+orange\r\n+apple\r\n+one\r\n+two\r\n+three\r\n+orange\r\n"
#define S09b  "~0\r\n"

#define S10a  "-Error\r\n"

#define S11d  ",1.23\r\n"
#define S11e  ",er\r\n"
#define S11f  ",\r\n"

#define S12a  "!21\r\nSYNTAX invalid syntax\r\n"
#define S12c  "!3\r\nfoo\r\n"

#define S14b  "(\r\n"

#define S15a  "+OK\r\n"
#define S15b  "+\r\n"

#define S16a  "s11\r\n"

#define S17a  "$l\r\nhh\r\n"

void test_wire_to_nodes()
{
   for (auto const& elem: test_data) {
      check_resp3_to_nodes(elem);
   }
}

}  // namespace

int main()
{
   test_wire_to_nodes();
   return boost::report_errors();
}

// clang-format on
