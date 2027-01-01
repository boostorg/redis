/* Copyright (c) Marcelo Zimbres Silva (mzimbres@gmail.com)
 *
 * Distributed under the Boost Software License, Version 1.0. (See
 * accompanying file LICENSE.txt)
 */

#include <boost/redis/error.hpp>
#include <boost/redis/resp3/deprecated/parser.hpp>

#include <boost/assert.hpp>

#include <charconv>
#include <cstddef>
#include <limits>
#include <algorithm>

namespace boost::redis::resp3::deprecated {

void to_int(std::size_t& i, std::string_view sv, system::error_code& ec)
{
   auto const res = std::from_chars(sv.data(), sv.data() + std::size(sv), i);
   if (res.ec != std::errc())
      ec = error::not_a_number;
}

parser::parser() { reset(); }

void parser::reset()
{
   depth_ = 0;
   sizes_ = default_sizes;
   bulk_length_ = default_bulk_length;
   bulk_ = type::invalid;
   consumed_ = 0;
}

std::size_t parser::get_consumed() const noexcept { return consumed_; }

bool parser::done() const noexcept
{
   return depth_ == 0 && bulk_ == type::invalid && consumed_ != 0;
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

auto parser::consume(std::string_view view, system::error_code& ec) noexcept -> parser::result
{
   switch (bulk_) {
      case type::invalid:
      {
         auto const pos = view.find(sep, consumed_);
         if (pos == std::string::npos)
            return {};  // Needs more data to proceeed.

         auto const t = to_type(view.at(consumed_));
         auto const content = view.substr(consumed_ + 1, pos - 1 - consumed_);
         auto const ret = consume_impl(t, content, ec);
         if (ec)
            return {};

         consumed_ = pos + 2;
         if (!bulk_expected())
            return ret;
      }
         [[fallthrough]];

      default:  // Handles bulk.
      {
         // Written so that a huge bulk_length_ can't overflow span.
         auto const available = std::size(view) - consumed_;
         if (available < 2 || (available - 2) < bulk_length_)
            return {};  // Needs more data to proceeed.

         auto const span = bulk_length_ + 2;

         auto const bulk_view = view.substr(consumed_, bulk_length_);
         node_type const ret = {bulk_, 0, depth_, bulk_view};
         bulk_ = type::invalid;
         commit_elem();

         consumed_ += span;
         return ret;
      }
   }
}

auto parser::consume_impl(type t, std::string_view elem, system::error_code& ec)
   -> parser::node_type
{
   BOOST_ASSERT(!bulk_expected());

   node_type ret;
   switch (t) {
      case type::streamed_string_part:
      {
         to_int(bulk_length_, elem, ec);
         if (ec)
            return {};

         if (bulk_length_ == 0) {
            // A zero-length part terminates a streamed string, so it can't
            // appear at depth 0: it would overwrite the sentinel in sizes_[0].
            if (depth_ == 0) {
               ec = error::invalid_data_type;
               return {};
            }

            ret = {type::streamed_string_part, 0, depth_, {}};
            sizes_[depth_] = 1;  // We are done.
            bulk_ = type::invalid;
            commit_elem();
         } else {
            bulk_ = type::streamed_string_part;
         }
      } break;
      case type::blob_error:
      case type::verbatim_string:
      case type::blob_string:
      {
         if (std::empty(elem)) {
            ec = error::empty_field;
            return {};
         }

         if (elem.front() == '?') {
            // NOTE: This can only be triggered with blob_string.
            // Trick: A streamed string is read as an aggregate of
            // infinite length. When the streaming is done the server
            // is supposed to send a part with length 0.
            if (depth_ >= max_embedded_depth) {
               ec = error::exceeeds_max_nested_depth;
               return {};
            }

            sizes_[++depth_] = (std::numeric_limits<std::size_t>::max)();
            ret = {type::streamed_string, 0, depth_, {}};
         } else {
            to_int(bulk_length_, elem, ec);
            if (ec)
               return {};

            bulk_ = t;
         }
      } break;
      case type::boolean:
      {
         if (std::empty(elem)) {
            ec = error::empty_field;
            return {};
         }

         if (elem.at(0) != 'f' && elem.at(0) != 't') {
            ec = error::unexpected_bool_value;
            return {};
         }

         ret = {t, 0, depth_, elem};
         commit_elem();
      } break;
      case type::doublean:
      case type::big_number:
      case type::number:
      {
         if (std::empty(elem)) {
            ec = error::empty_field;
            return {};
         }
      }
         [[fallthrough]];
      case type::simple_error:
      case type::simple_string:
      case type::null:
      {
         ret = {t, 0, depth_, elem};
         commit_elem();
      } break;
      case type::push:
      case type::set:
      case type::array:
      case type::attribute:
      case type::map:
      {
         std::size_t l = static_cast<std::size_t>(-1);
         to_int(l, elem, ec);
         if (ec)
            return {};

         ret = {t, l, depth_, {}};
         if (l == 0) {
            commit_elem();
         } else {
            if (depth_ >= max_embedded_depth) {
               ec = error::exceeeds_max_nested_depth;
               return {};
            }

            auto const m = element_multiplicity(t);
            if (l > (std::numeric_limits<std::size_t>::max)() / m) {
               ec = error::incompatible_size;
               return {};
            }

            ++depth_;

            sizes_[depth_] = l * m;
         }
      } break;
      default:
      {
         ec = error::invalid_data_type;
         return {};
      }
   }

   return ret;
}

bool parser::is_parsing() const noexcept
{
   auto const v = depth_ == 0 && sizes_ == default_sizes && bulk_length_ == default_bulk_length &&
                  bulk_ == type::invalid && consumed_ == 0;

   return !v;
}

}  // namespace boost::redis::resp3::deprecated
