/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#include <boost/redis/error.hpp>
#include <boost/redis/resp3/experimental/parser.hpp>

#include <boost/assert.hpp>

#include <charconv>
#include <cstddef>
#include <limits>
#include <algorithm>

namespace boost::redis::resp3::experimental {

namespace detail
{

void simple_parser::clear()
{
   type_ = type::invalid;
   size_ = 0;
   last_cr_pos_ = 0;
   last_lf_pos_ = 0;
   pos_ = 0;
}

void simple_parser::on_digit(char c, system::error_code& ec)
{
   switch (type_) {
      case type::number:
      {
         if (number_.size() == static_string_type::static_capacity) {
            ec = error::not_a_number;
            return;
         }

         number_.push_back(c);
      } break;
      case type::streamed_string_part:
      case type::blob_error:
      case type::verbatim_string:
      case type::blob_string:
      case type::push:
      case type::set:
      case type::array:
      case type::attribute:
      case type::map:
      {
         static constexpr std::size_t max_size = (std::numeric_limits<std::size_t>::max)();
         auto const digit = static_cast<std::size_t>(c - '0');
         if (size_ > (max_size - digit) / 10u) {
            ec = error::not_a_number;
            return;
         }

         size_ = size_ * 10u + digit;
      } break;
      case type::boolean:
      {
         ec = error::unexpected_bool_value;
      } break;
      default: {}
   }
}

void simple_parser::on_sign(char c, system::error_code& ec)
{
   switch (type_) {
      case type::number:
      {
         if (pos_ != 1ULL) {
            ec = error::not_a_number;
            return;
         }

         number_.push_back(c);
      } break;
      case type::big_number:
      case type::doublean:
      case type::simple_error:
      case type::simple_string: break;
      default:
      {
         ec = error::invalid_data_type;
         return;
      }
   }
}

auto simple_parser::on_bool_value(std::size_t v, system::error_code& ec) -> void
{
   switch (type_) {
      case type::boolean:
      {
         if (pos_ != 1u) {
            ec = error::invalid_data_type;
            return;
         }

         size_ = v; 
      } break;

      case type::doublean:
      case type::simple_string:
      case type::simple_error:
         break;

      default:
      {
         ec = error::not_a_number;
         return;
      }
   }
}

void simple_parser::add(char c, system::error_code& ec)
{
   BOOST_ASSERT(!header_done());

   switch (c) {
      case '\n':
      {
         BOOST_ASSERT(type_ != type::invalid);
         last_lf_pos_ = pos_;
      } break;

      case '\r':
      {
         last_cr_pos_ = pos_;
      } break;

      case '?':
      {
         if (pos_ == 1)
            type_ = type::streamed_string;

      } break;

      case '+': on_sign('+', ec); break;
      case '-': on_sign('-', ec); break;

      case 't': on_bool_value(1u, ec); break;
      case 'f': on_bool_value(0u, ec); break;

      case '0':
      case '1':
      case '2':
      case '3':
      case '4':
      case '5':
      case '6':
      case '7':
      case '8':
      case '9':
      {
         on_digit(c, ec);
      } break;

      default:
      {
         switch (type_) {
            case type::doublean:
            case type::simple_error:
            case type::simple_string:
               break;

            case type::boolean:
            {
               ec = error::unexpected_bool_value;
            } break;

            default:
            {
               ec = error::not_a_number;
               return;
            }
         }
      }
   }
}

void simple_parser::set_type(char c, system::error_code& ec)
{
   switch (c) {
      case ':':
         type_ = type::number;
         break;
      case ',':
         type_ = type::doublean;
         break;
      case '#':
         type_ = type::boolean;
         break;
      case '_':
         type_ = type::null;
         break;

      // Simple types with a size, that is only known after \r\n arrives.
      // We set it to max so it is not considered done. Part of this data
      // can be passed to the user as it arrives.
      case '+':
         type_ = type::simple_string;
         size_ = unknown_size;
         break;
      case '-':
         type_ = type::simple_error;
         size_ = unknown_size;
         break;
      case '(':
         type_ = type::big_number;
         size_ = unknown_size;
         break;

      // Blob types
      case '!':
         type_ = type::blob_error;
         break;
      case '=':
         type_ = type::verbatim_string;
         break;
      case '$':
         type_ = type::blob_string;
         break;
      case ';':
         type_ = type::streamed_string_part;
         break;

      // Aggregates
      case '>':
         type_ = type::push;
         break;
      case '~':
         type_ = type::set;
         break;
      case '*':
         type_ = type::array;
         break;
      case '|':
         type_ = type::attribute;
         break;
      case '%':
         type_ = type::map;
         break;
      default:
         ec = redis::error::invalid_data_type;
   }
}

node_view simple_parser::on_simple_string(std::size_t i, std::size_t offset, std::string_view data, system::error_code&)
{
   std::size_t str_size = i - offset;

   if (str_size > 1) {
      str_size -= 2;
   } else {
      str_size -= 1;
   }

   auto const view = data.substr(offset, str_size);
   size_ = 0;
   return {type_, size_, i, view};
}

node_view simple_parser::handle_header(std::string_view data, system::error_code& ec)
{
   std::size_t offset = 0;
   if (pos_ == 0u && !data.empty()) {
      number_.clear();
      set_type(data.front(), ec);
      if (ec)
         return {};

      offset = 1;
      pos_ += 1;
   }

   std::size_t i = offset;
   for (; i < data.size() && !header_done(); ++i) {
      add(data[i], ec);
      if (ec)
         return {};

      pos_ += 1;
   }

   if (header_done()) {
      switch (type_) {
         case type::streamed_string_part:
         case type::blob_error:
         case type::verbatim_string:
         case type::blob_string:
         {
            // The header size, size_ and the trailing separator must not be
            // added together: if that overflows to zero no bytes are consumed,
            // and the parser commits the same element until it walks below
            // sizes_[0].
            if (size_ > (std::numeric_limits<std::size_t>::max)() - 2u) {
               ec = error::incompatible_size;
               return {};
            }

            auto const view = data.substr(i, size_);
            auto const remaining = size_ + 2u;
            auto const consumed = (std::min)(remaining, data.size() - i);
            size_ = remaining - consumed;

            return {type_, size_, i + consumed, view};
         } break;

         case type::doublean:
         case type::big_number:
         {
            if (last_cr_pos_ == 1u) {
               ec = error::empty_field;
               return {};
            }

            return on_simple_string(i, offset, data, ec);
         } break;

         case type::simple_error:
         case type::simple_string:
         {
            return on_simple_string(i, offset, data, ec);
         } break;

         case type::attribute:
         case type::map:
         {
            if (size_ > (std::numeric_limits<std::size_t>::max)() / 2u) {
               ec = error::incompatible_size;
               return {};
            }

            auto const tmp = size_;
            size_ *= 2u;
            return {type_, tmp, i, {}};
         }
         case type::number:
         {
            if (last_cr_pos_ == 1u) {
               ec = error::empty_field;
               return {};
            }

            return {type_, 0ULL, i, number_};
         }
         case type::boolean:
         {
            if (last_cr_pos_ == 1u) {
               ec = error::empty_field;
               return {};
            }

            if (size_ > 1ULL) {
               ec = error::unexpected_bool_value;
               return {};
            }

            return {type_, 0ULL, i, {bool_values[size_]}};
         }
         default:
         {
            return {type_, size_, i, {}};
         }
      }
   } else {
      switch (type_) {
         case type::simple_string:
         case type::simple_error:
         case type::big_number:
         {
            auto view = data.substr(offset, i - offset);
            if (!view.empty() && view.back() == '\r')
               view.remove_suffix(1u);
            return {type_, size_, i, view};
         } break;
         default:
         {
            // Needs more
            return {type::invalid, unknown_size, i, {}};
         }
      }
   }

   BOOST_ASSERT(false);
   return {};
}

node_view simple_parser::handle_blob_part(std::string_view view)
{
   view = view.substr(0, size_);
   size_ -= view.size();

   auto const consumed = view.size();

   if (size_ == 1) {
      view.remove_suffix(1);
   } else if (size_ == 0) {
      if (view.size() > 1) {
         view.remove_suffix(2);
      } else {
         view.remove_suffix(1);
      }
   }

   return {type_, size_, consumed, view};
}

node_view simple_parser::write(std::string_view view, system::error_code& ec)
{
   if (header_done()) {
      return handle_blob_part(view);
   } else {
      return handle_header(view, ec);
   }
}

bool simple_parser::header_done() const noexcept
{
   // TODO: Add assertts.
   //BOOST_ASSER(t == type::null != pos_ != 3);
   //BOOST_ASSER(t != type::null != pos_ < 4);
   //BOOST_ASSER(t != type::invalid);
   return (last_cr_pos_ + 1) == last_lf_pos_;
}

}

parser::parser() { reset(); }

void parser::rewind()
{
   consumed_ = 0;
}

void parser::reset()
{
   depth_ = 0;
   sizes_ = default_sizes;
   consumed_ = 0;
   header_.clear();
}

std::size_t parser::get_consumed() const noexcept { return consumed_; }

bool parser::done() const noexcept
{
   return depth_ == 0 &&
          consumed_ != 0 &&
          header_.empty();
}

void parser::commit_elem() noexcept
{
   BOOST_ASSERT(depth_ <= max_embedded_depth);
   --sizes_[depth_];
   // sizes_[0] is a sentinel: never walk below it, even if it reaches zero.
   while (depth_ != 0 && sizes_[depth_] == 0) {
      --depth_;
      --sizes_[depth_];
   }
}

void parser::on_aggregate(std::size_t len, system::error_code& ec)
{
   if (depth_ == max_embedded_depth) {
      ec = error::exceeeds_max_nested_depth;
      return;
   }

   sizes_[++depth_] = len;
   header_.clear();
}

auto parser::consume(std::string_view view, system::error_code& ec) noexcept -> parser::result
{
   BOOST_ASSERT(view.size() >= consumed_);

   view.remove_prefix(consumed_);

   if (view.size() == 0u)
      return std::nullopt;

   auto ret = header_.write(view, ec);
   if (ec) {
      return {};
   }

   consumed_ += ret.depth;
   ret.depth = depth_;

   // TODO: Move this check into the switch. boolean will exit here if false and
   // in the switch if it is true. This is confusing.
   if (ret.aggregate_size == 0u) {
      commit_elem();
      header_.clear();
      return ret;
   }

   switch (ret.data_type) {
      case type::invalid:
      {
         return std::nullopt;
      } break;
      case type::boolean:
      {
         commit_elem();
         header_.clear();
      } break;
      case type::array:
      case type::push:
      case type::set:
      {
         on_aggregate(ret.aggregate_size, ec);
      } break;
      case type::map:
      case type::attribute:
      {
         on_aggregate(2UL * ret.aggregate_size, ec);
      } break;

      default: {}
   }

   return ret;
}

bool parser::is_parsing() const noexcept
{
   auto const v = depth_ == 0 &&
                  sizes_ == default_sizes &&
                  consumed_ == 0 &&
                  header_.empty();

   return !v;
}

}  // namespace boost::redis::resp3
