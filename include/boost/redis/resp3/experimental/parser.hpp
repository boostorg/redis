/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#ifndef BOOST_REDIS_RESP3_EXPERIMENTAL_PARSER_HPP
#define BOOST_REDIS_RESP3_EXPERIMENTAL_PARSER_HPP

#include <boost/redis/resp3/node.hpp>
#include <boost/system/error_code.hpp>
#include <boost/static_string/static_string.hpp>

#include <array>
#include <limits>
#include <optional>
#include <string_view>

namespace boost::redis::resp3::experimental {

namespace detail
{
// Parses REPS3 non-aggregate types.
class simple_parser {
public:
   static constexpr std::int64_t unknown_size = std::numeric_limits<std::int64_t>::max();

private:
   static constexpr std::int64_t int64_max_digits = (std::numeric_limits<std::int64_t>::digits10);
   static constexpr char const* bool_values[] = {"f", "t"};

   using static_string_type = static_string<int64_max_digits + 1>;

   type type_ = type::invalid;
   std::size_t size_ = 0;
   std::size_t pos_ = 0;
   std::size_t last_cr_pos_ = 0;
   std::size_t last_lf_pos_ = 0;
   static_string_type number_;

   auto header_done() const noexcept -> bool;
   auto on_sign(char c, system::error_code& ec) -> void;
   auto on_digit(char c, system::error_code&) -> void;
   auto on_simple_string(std::size_t i, std::size_t offset, std::string_view data, system::error_code&) -> node_view;
   auto on_bool_value(std::size_t c, system::error_code&) -> void;
   auto add(char c, system::error_code& ec) -> void;
   auto set_type(char c, system::error_code& ec) -> void;
   auto handle_header(std::string_view data, system::error_code& ec) -> node_view;
   auto handle_blob_part(std::string_view data) -> node_view;

public:
   auto clear() -> void;
   auto empty() const noexcept  -> bool{ return pos_ == 0u; }

   // To avoid extending the return type with yet another field, the
   // node_view::depth with be set with the consumed bytes.
   //
   // Return value
   //
   // - number:  { type::number,  <value>,   <bytes-consumed>, "+"/"-" };
   // - boolean: { type::boolean, undefined, <bytes-consumed>, "t"/"f" };
   //
   auto write(std::string_view data, system::error_code& ec) -> node_view;
};

} // detail

class parser {
public:
   static constexpr std::int64_t unknown_size = detail::simple_parser::unknown_size;

   using node_type = basic_node<std::string_view>;
   using result = std::optional<node_type>;

   static constexpr std::size_t max_embedded_depth = 5;
   static constexpr std::string_view sep = "\r\n";

private:
   using sizes_type = std::array<std::size_t, max_embedded_depth + 1>;
   
   detail::simple_parser header_{};

   // sizes_[0] = 2 because the sentinel must be more than 1.
   static constexpr sizes_type default_sizes = {
      {2, 1, 1, 1, 1, 1}
   };

   // The current depth. Simple data types will have depth 0, whereas
   // the elements of aggregates will have depth 1. Embedded types
   // will have increasing depth.
   std::size_t depth_;

   // The parser supports up to 5 levels of nested structures. The
   // first element in the sizes stack is a sentinel and must be
   // different from 1.
   sizes_type sizes_;

   // The number of bytes consumed from the buffer.
   std::size_t consumed_;

   void commit_elem() noexcept;

   void on_aggregate(std::size_t len, system::error_code& ec);

public:
   parser();

   // Returns true when the parser is done with the current message.
   [[nodiscard]]
   auto done() const noexcept -> bool;

   auto get_consumed() const noexcept -> std::size_t;

   auto consume(std::string_view view, system::error_code& ec) noexcept -> result;

   void reset();

   bool is_parsing() const noexcept;

   void rewind();
};

}  // namespace boost::redis::resp3::experimental

#endif  // BOOST_REDIS_RESP3_EXPERIMENTAL_PARSER_HPP
