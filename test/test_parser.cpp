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
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "print_node.hpp"
#include "sansio_utils.hpp"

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

// TODO: this is duplicated
void print_resp3_str(std::ostream& os, std::string_view str)
{
   os << '"';
   for (auto const c: str) {
      if (c == '\r') {
         os << "\\r";
      } else if (c == '\n') {
         os << "\\n";
      } else {
         os << c;
      }
   }
   os << '"';
}

// Adapter that just stores the nodes it receives.
struct node_receiver {
   std::vector<node> nodes_;
   void on_init() { }
   void on_done() { }
   void on_node(resp3::node_view const& nd, error_code&)
   {
      nodes_.push_back({});
      nodes_.back().data_type = nd.data_type;
      nodes_.back().aggregate_size = nd.aggregate_size;
      nodes_.back().depth = nd.depth;
      nodes_.back().value = nd.value;
   }
};

struct test_data_elem {
   // Store parts of a complete resp3 message e.g.
   //
   //   ":12" "34" "\r\n"
   std::vector<std::string_view> parts;

   // The sequence of nodes that parse() is expected to push into the adapter.
   std::vector<node> expected;

   // Expected error if any.
   error_code ec;
};

void check_resp3_to_nodes(test_data_elem const& data)
{
   error_code ec;
   node_receiver recv;
   parser p;

   auto iter = data.parts.begin();

   // Passes the message parts to the adapter until parse() returns true i.e.
   // it is either done or an error ocurrs.
   for (;;) {
      BOOST_ASSERT(iter != data.parts.end());

      p.rewind();

      //std::cout << std::string_view{msg} << std::endl;
      if (parse(p, *iter, recv, ec))
         break;

      BOOST_ASSERT(!ec);
      iter++;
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
      std::cout << "Failed on input: \n";
      for (auto part: data.parts)
      {
         std::cout << "  ";
         print_resp3_str(std::cout, part);
         std::cout << "\n";
      }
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

, { { {"*3\r\n$2\r\n11\r\n$2\r\n22\r\n$1\r\n3\r\n"}}
  , { {type::array,       3, 0,   ""}
    , {type::blob_string, 0, 1, "11"}
    , {type::blob_string, 0, 1, "22"}
    , {type::blob_string, 0, 1,  "3"} }
  , {}
  }

, { { {"*0\r\n"}}
  , { {type::array, 0, 0, ""} }
  , {}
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

, { { {",1.23\r\n"}}
  , { {type::doublean, 0, 0, "1.23"}}
  , {}
  }

, { {{",\r\n"}}
  , {}
  , {error::empty_field}
  }

// Bug: The parser should report this is not a double.
, { {{",er\r\n"}}
  , { {type::doublean, 0, 0, "er"}}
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

, { {{":42d9\r\n"}}
  , {}
  , {error::not_a_number}
  }

, { { {":-42\r\n"}}
  , { {type::number, 0, 0, "-42"}}
  , {}
  }

, { {{":1234"}, {"56789\r\n"}}
  , {{type::number, 0ULL, 0LL, "123456789"}}
  , {}
  }

// type::streamed_string

, { { {"$?\r\n"}}
  , { {type::streamed_string, 0, 0, ""} }
  , {}
  }

// type::streamed_string_part

, { {{";0\r\n\r\n"}}
  , { {type::streamed_string_part, 0, 0, ""} }
  , {}
  }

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
  , { {type::blob_string, 1, 0, ""}
    , {type::blob_string, 0, 0, ""}}
  , {}
  }

, { {{"$11\r\nhello"}, {" world\r\n<ignore>"}}
  , { {type::blob_string, 8, 0,  "hello"}
    , {type::blob_string, 0, 0, " world"} }
  , {}
  }

, { { {"$11\r\nhello world\r\n<ignore>"}}
  , { {type::blob_string, 0, 0, "hello world"}}
  , {}
  }

, { {{"$11\r\nboos"}, {"t.redi"}, {"s\r\n"}}
  , { {type::blob_string, 9, 0,   "boos"}
    , {type::blob_string, 3, 0, "t.redi"}
    , {type::blob_string, 0, 0,      "s"} }
  , {}
  }

, { {{"$5\r\nboost\r"}, {"\n<ignore>"}}
  , { {type::blob_string, 1, 0, "boost"}
    , {type::blob_string, 0, 0,      ""} }
  , {}
  }

, { {{"$1"}, {"4\r"}, {"\n"}, {"aaaaaaaaaaaaaa\r\n"}}
  , { {type::blob_string, 16, 0, ""}
    , {type::blob_string,  0, 0, "aaaaaaaaaaaaaa"} }
  , {}
  }

, { {{"$l\r\nhh\r\n"}}
  , {}
  , {error::not_a_number}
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
  , { {type::simple_string, parser::unknown_size, 0, "abcdefg"}
    , {type::simple_string,                    0, 0,        ""}}
  , {}
  }

, { {{"+ab\r"}, {"cd\r\n"}}
  , { {type::simple_string, parser::unknown_size, 0, "ab"} // BUG (known), should be ab\r.
    , {type::simple_string,                    0, 0, "cd"} }
  , {}
  }

, { {{"+\r\n"}}
  , { {type::simple_string, 0, 0, ""} }
  , {}
  }

// type::set

, { {{"~2\r\n+one\r\n:42\r\n"}}
  , { {          type::set,  2, 0,    ""}
    , {type::simple_string,  0, 1, "one"}
    , {       type::number,  0, 1,  "42"} }
  , {}
  }

, { {{"~2\r\n~2\r\n+one\r\n:42\r\n:42\r\n"}}
  , { {          type::set,  2, 0,    ""}
    , {          type::set,  2, 1,    ""}
    , {type::simple_string,  0, 2, "one"}
    , {       type::number,  0, 2,  "42"}
    , {       type::number,  0, 1,  "42"} }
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
  , { {type::map,                                  2, 0,     ""}
    , {type::simple_string,  parser::unknown_size, 1,     ""}
    , {type::simple_string,  parser::unknown_size, 1,    "a"}
    , {type::simple_string,                        0, 1,    "b"}
    , {type::simple_string,                        0, 1,   "cd"}
    , {type::simple_string,                        0, 1,   "ef"}
    , {type::simple_string,                        0, 1,   "gh"}}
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

, { { {"%1\r\n", ":", "123\r\n:456\r\n"} }
  , { {type::map,    1, 0,       ""}
    , {type::number, 0, 1, "123"}
    , {type::number, 0, 1, "456"} }
  , {}
  }

// type::push

, { {{">4\r\n+pubsub\r\n+message\r\n+some-channel\r\n+some message\r\n"}}
  , { {type::push,          4, 0,             ""}
    , {type::simple_string, 0, 1,       "pubsub"}
    , {type::simple_string, 0, 1,      "message"}
    , {type::simple_string, 0, 1, "some-channel"}
    , {type::simple_string, 0, 1, "some message"} }
  , {}
  }

// type::attribute

, { {{"|1\r\n+key-popularity\r\n%2\r\n$1\r\na\r\n,0.1923\r\n$1\r\nb\r\n,0.0012\r\n"}}
  , { {type::attribute,     1, 0,               ""}
    , {type::simple_string, 0, 1, "key-popularity"}
    , {type::map,           2, 1,               ""}
    , {type::blob_string,   0, 2,              "a"}
    , {type::doublean,      0, 2,         "0.1923"}
    , {type::blob_string,   0, 2,              "b"}
    , {type::doublean,      0, 2,         "0.0012"} }
  , {}
  }

// Invalid type

, { {{"s11\r\n"}}
  , {}
  , {error::invalid_data_type}
  }

// Sizes that overflow

, { {{"$18446744073709551615\r\n"}}
  , {}
  , {error::incompatible_size}
  }

, { {{"$18446744073709551616\r\n"}}
  , {}
  , {error::not_a_number}
  }

, { {{"*99999999999999999999\r\n"}}
  , {}
  , {error::not_a_number}
  }

, { {{"%9223372036854775808\r\n"}}
  , {}
  , {error::incompatible_size}
  }

, { {{"|9223372036854775809\r\n"}}
  , {}
  , {error::incompatible_size}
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


void test_wire_to_nodes()
{
   for (auto const& elem: test_data) {
      check_resp3_to_nodes(elem);
   }
}

// The end of a blob used to be computed as header + size + separator. When that
// overflows to zero the parser consumed nothing, so it parsed the same header
// again and again, and walked below the start of its sizes array.
void test_blob_size_overflow()
{
   std::string_view const msgs[] = {
      "$18446744073709551591\r\n",  // 23 + size + 2 is zero
      "!18446744073709551591\r\n",
      "=18446744073709551591\r\n",
      ";18446744073709551591\r\n",
      "$18446744073709551613\r\n",  // The biggest size that is accepted
   };

   for (auto const msg : msgs) {
      error_code ec;
      node_receiver recv;
      parser p;

      BOOST_TEST_NOT(parse(p, msg, recv, ec));  // Needs more data.
      BOOST_TEST_EQ(ec, error_code{});
      BOOST_TEST_EQ(p.get_consumed(), msg.size());
   }
}

}  // namespace

int main()
{
   test_wire_to_nodes();
   test_blob_size_overflow();
   return boost::report_errors();
}

// clang-format on
