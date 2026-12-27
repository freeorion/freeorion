//! GiGi - A GUI for OpenGL
//!
//!  Copyright (C) 2003-2008 T. Zachary Laine <whatwasthataddress@gmail.com>
//!  Copyright (C) 2013-2021 The FreeOrion Project
//!
//! Released under the GNU Lesser General Public License 2.1 or later.
//! Some Rights Reserved.  See COPYING file or https://www.gnu.org/licenses/lgpl-2.1.txt
//! SPDX-License-Identifier: LGPL-2.1-or-later

#include <cctype>
#if __has_include(<charconv>)
  #include <charconv>
#endif
#include <cmath>
#include <fstream>
#include <iterator>
#include <numeric>
#include <shared_mutex>
#include <sstream>
#include <boost/format.hpp>
#include <boost/xpressive/regex_actions.hpp>
#include <boost/xpressive/xpressive.hpp>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <GG/Base.h>
#include <GG/Font.h>
#include <GG/GUI.h>
#include <GG/StyleFactory.h>
#include <GG/PathToString.h>
#include <GG/utf8/utf8.h>


#define DEBUG_DETERMINELINES 0

namespace {
    std::mutex freetype_mutex;
}

GG::Font::FTFaceWrapper::~FTFaceWrapper()
{
    std::scoped_lock ft_lock{freetype_mutex};
    if (m_face)
        FT_Done_Face(m_face);
}

using namespace GG;

namespace {
    constexpr uint32_t WIDE_SPACE = ' ';
    constexpr uint32_t WIDE_NEWLINE = '\n';
    constexpr uint32_t WIDE_CR = '\r';
    constexpr uint32_t WIDE_FF = '\f';
    constexpr uint32_t WIDE_TAB = '\t';

    template <typename T>
    [[nodiscard]] constexpr auto abs(T i) noexcept { return (i >= T{0}) ? i : -i; }

    template <typename T>
    constexpr T NextPowerOfTwo(T input)
    {
        if constexpr (T{-1} <= T{0}) // std::is_signed_v doesn't work due to X and Y being in namespace GG, so can't easily specialized std::is_signed in the macro that defines X and Y
            input = abs(input);
        T value{1};
        while (value < input)
            value *= 2;
        return value;
    }
    static_assert(NextPowerOfTwo(-15) == 16);
    static_assert(NextPowerOfTwo(Y{-15}) == Y{16});
    static_assert(NextPowerOfTwo(X0) == X1);
    static_assert(NextPowerOfTwo(2) == 2);
    static_assert(NextPowerOfTwo(3) == 4);
    static_assert(NextPowerOfTwo(4) == 4);


    /** This is used to collect data on the glyphs as they are recorded into buffers,
      * for use in creating Glyph objects at the end of Font's constructor.*/
    struct TempGlyphData
    {
        constexpr TempGlyphData() noexcept = default;
        constexpr TempGlyphData(Pt ul_, Pt lr_, int8_t y_ofs, int8_t lb, int8_t a) noexcept :
            ul(ul_), lr(lr_), y_offset(y_ofs), left_b(lb), adv(a) {}
        Pt       ul, lr;        ///< area of glyph subtexture within texture
        int8_t   y_offset = 0;  ///< vertical offset to draw texture (may be negative!)
        int8_t   left_b = 0;    ///< left bearing (see Glyph)
        int8_t   adv = 0;       ///< advance of glyph (see Glyph)
    };

    // utility to less verbosely quiet warnings
    template <typename T>
    [[nodiscard]] constexpr std::size_t to_sz_t(T i) noexcept { return static_cast<std::size_t>(abs(Value(i))); }

    /// A two dimensional grid of pixels that expands to
    /// fit any write much like an stl vector, but in 2d.
    template<typename T>
    class Buffer2d
    {
    public:
        /// Create a new 2D buffer
        /// \param initial_width Initial width to allocate
        /// \param initial_height Initial height to allocate
        /// \param default_value The value to fill empty space with whenever it appears
        Buffer2d(X initial_width, Y initial_height, T default_value):
            m_capacity_width(abs(initial_width)),
            m_capacity_height(abs(initial_height)),
            m_data(to_sz_t(abs(initial_width))*to_sz_t(abs(initial_height)), default_value),
            m_current_width(abs(initial_width)),
            m_current_height(abs(initial_height)),
            m_default_value(std::move(default_value))
        {}

        /// Access point \x,\y, expanding the buffer if it does not exist yet
        T& at(X x, Y y)
        {
            EnsureFit(x, y);
            return this->get(x,y);
        }

        /// Access point \x, \y without any checks
        T& get(X x, Y y) noexcept(noexcept(std::declval<std::vector<T>>()[Value(X{})*Value(X{}) + Value(Y{})]))
        { return m_data[Value(m_capacity_width)*Value(y) + Value(x)]; }

        /// Returns the current highest x the user has requested to exist
        X CurrentWidth() const noexcept { return m_current_width; }

        /// Returns the current highest y the user has requested to exist
        Y CurrentHeight() const noexcept { return m_capacity_height; }

        /// Returns the actual width of the storage area allocated so far
        X BufferWidth() const noexcept { return m_capacity_width; }

        /// Returns the actual height of the storage area allocated so far
        Y BufferHeight() const noexcept { return m_capacity_height; }

        /// Return a pointer to the storage buffer where the data is kept
        T* Buffer() noexcept { return m_data.data(); }

        /// Returns the size of the storage buffer where the data is kept
        auto BufferSize() const noexcept { return m_data.size(); }

        /// Makes the size of the underlying buffer the smallest power of power of two
        /// rectangle that can accommodate CurrentWidth() and CurrentHeight()
        void MakePowerOfTwo()
        { ResizeCapacity(NextPowerOfTwo(m_current_width), NextPowerOfTwo(m_current_height)); }

    private:
        X m_capacity_width; // How wide the reserved buffer is
        Y m_capacity_height; // How hight the reserved buffer is
        std::vector<T> m_data;
        X m_current_width; // The highest x coordinate written to
        Y m_current_height; // The highest y coordinate written to
        const T m_default_value; // The value with which to fill all emerging empty slots in the buffer

        void EnsureFit(X x, Y y)
        {
            X new_width = std::max(m_current_width, abs(x) + 1); // Zero indexed => width = max_x + 1
            Y new_height = std::max(m_current_height, abs(y) + 1); // Also zero indexed
            X new_capacity_width = m_capacity_width;
            Y new_capacity_height = m_capacity_height;
            while (new_width > new_capacity_width)
                new_capacity_width *= 2;
            while (new_height > new_capacity_height)
                new_capacity_height *= 2;

            ResizeCapacity(new_capacity_width, new_capacity_height);
            m_current_width = new_width;
            m_current_height = new_height;
        }

        void ResizeCapacity(X new_capacity_width, Y new_capacity_height)
        {
            new_capacity_width = abs(new_capacity_width);
            new_capacity_height = abs(new_capacity_height);
            // If there really was a change, we need to recreate our storage.
            // This is expensive, but since we double the size every time,
            // the cost of adding data here in some sane order is amortized constant
            if (new_capacity_width != m_capacity_width || new_capacity_height != m_capacity_height) {
                // Create new storage and copy old data. A linear copy won't do, there
                // will be a new mapping from 2d indexes to 1d memory.
                std::vector<T> new_data(to_sz_t(new_capacity_width)*to_sz_t(new_capacity_height), m_default_value);
                for (Y y_i = Y0; y_i < m_current_height && y_i < new_capacity_height; ++y_i) {
                    for (X x_i = X0; x_i < m_current_width && x_i < new_capacity_width; ++x_i) {
                        unsigned pos = Value(new_capacity_width) * Value(y_i) + Value(x_i);
                        new_data[pos] = get(x_i, y_i);
                    }
                }
                std::swap(m_data, new_data);
                m_capacity_width = new_capacity_width;
                m_capacity_height = new_capacity_height;
            }
        }
    };


    FT_Library GetFreeTypeLibrary() {
        static struct FTLibraryWrapper {
            FTLibraryWrapper()
            {
                if (FT_Init_FreeType(std::addressof(library)))
                    throw FailedFTLibraryInit("Unable to initialize FreeType font library object");
            }
            ~FTLibraryWrapper() { FT_Done_FreeType(library); }
            FT_Library library = nullptr;
        } library;
        return library.library;
    }


    constexpr double ITALICS_SLANT_ANGLE = 12; // degrees
    const double ITALICS_FACTOR = 1.0 / tan((90 - ITALICS_SLANT_ANGLE) * 3.1415926 / 180.0); // factor used to shear glyphs ITALICS_SLANT_ANGLE degrees CW from straight up

    constexpr std::array<std::pair<uint32_t, uint32_t>, 2> PRINTABLE_ASCII_ALPHA_RANGES{{
        {0x41, 0x5B},
        {0x61, 0x7B}}};

    constexpr std::array<std::pair<uint32_t, uint32_t>, 7> PRINTABLE_ASCII_NONALPHA_RANGES{{
        {0x09, 0x0D},
        {0x20, 0x21},
        {0x30, 0x3A},
        {0x21, 0x30},
        {0x3A, 0x41},
        {0x5B, 0x61},
        {0x7B, 0x7F}}};
}

namespace {
    // writes 1-3 chars, starting at to_it, and outputs how many were written
    // written chars represent \a n as decimal digits
    constexpr auto ToChars = [](auto& to_it, uint8_t n) noexcept
    {
        uint8_t hundreds = n / 100;
        uint8_t remainder = n % 100;
        uint8_t tens = remainder / 10;
        uint8_t ones = n % 10;

        (*to_it) = ('0' + hundreds);
        to_it += (hundreds > 0);
        (*to_it) = ('0' + tens);
        to_it += (hundreds > 0 || tens > 0);
        (*to_it) = ('0' + ones);
        ++to_it;

        static_assert(noexcept((*std::declval<decltype(to_it)>()) += ('0' + uint8_t(24))));
        static_assert(noexcept(++std::declval<decltype(to_it)>()));
    };
    constexpr auto one_zero_nine = []() {
        std::array<char, 4> retval = {};
        auto it = retval.begin();
        ToChars(it, 109);
        return retval;
    }();
    static_assert(std::string_view{one_zero_nine.data()} == "109");
    constexpr auto three_zero = []() {
        std::array<char, 4> retval = {};
        auto it = retval.begin();
        ToChars(it, 30);
        return retval;
    }();
    static_assert(std::string_view{three_zero.data()} == "30");

#if defined(__cpp_lib_constexpr_string) && (__cpp_lib_constexpr_string >= 201907L) && defined(_MSC_VER)
    static_assert([](){
        const std::string str{"a"};
        return str.size() >= 1 &&
            str[str.size()] == 0 &&
            str[0] == 'a' &&
            *(str.data() + 0) == 'a' &&
            *(str.data() + 1) == 0;
        }());
#endif
    static_assert(noexcept(std::declval<const std::string>().data() + 1) &&
                  noexcept(std::declval<const std::string>().cbegin() + 1));

    constexpr auto ClrToChars = [](auto& to_it, const Clr c) noexcept
    {
        ToChars(to_it, c.r);
        *(to_it++) = ' ';
        ToChars(to_it, c.g);
        *(to_it++) = ' ';
        ToChars(to_it, c.b);
        *(to_it++) = ' ';
        ToChars(to_it, c.a);
    };

    constexpr std::size_t buf_sz = 6 + 4*4 + 1;
    constexpr std::array<std::string::value_type, buf_sz> rgba_buffer{"<rgba \0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"}; // rest should be nulls without being explicit, but are not considered appropriately initialized in constexpr evaluations in MSVC 2022 in my tests
    static_assert(rgba_buffer[22] == 0);
    static_assert(rgba_buffer[6] == 0);
    static_assert(rgba_buffer[5] == ' ');

    constexpr auto ToRGBATagChars(const Clr c) noexcept
    {
        auto buffer{rgba_buffer};
        auto it = buffer.begin() + 6;
        static_assert(noexcept(*(it++) = ' ') && noexcept(buffer.begin() + 6));
        ClrToChars(it, c);
        *it = '>';
        return buffer;
    }

    using namespace std::literals;

    constexpr auto chars_from_red{ToRGBATagChars(GG::CLR_RED)};
    static_assert("<rgba 255 0 0 255>"sv == std::string_view{chars_from_red.data()});

    constexpr auto chars_from_white{ToRGBATagChars(GG::CLR_WHITE)};
    static_assert("<rgba 255 255 255 255>"sv == std::string_view{chars_from_white.data()});
}


///////////////////////////////////////
// function GG::RgbaTag
///////////////////////////////////////
std::string GG::RgbaTag(Clr c)
{
    auto buffer{ToRGBATagChars(c)};
    return {buffer.data()};
}


///////////////////////////////////////
// TextFormat
///////////////////////////////////////
namespace GG {
GG_FLAGSPEC_IMPL(TextFormat);
}

namespace {
    constexpr auto one_bits = [](Flags<TextFormat> fmt) {
        using IT = Flags<TextFormat>::InternalType;
        static_assert(std::is_unsigned_v<IT>);
        static_assert(sizeof(IT) <= 8u);
        constexpr uint8_t NUM_BITS = sizeof(IT)*CHAR_BIT;

        uint8_t count = 0u;
        for (uint8_t bit = 0; bit < NUM_BITS; ++bit) {
            const auto bit_flag = TextFormat(IT(1) << bit);
            count += !!(fmt & bit_flag);
        }
        return count;
    };

    static_assert(one_bits(FORMAT_NONE) == 0u);
    static_assert(one_bits(FORMAT_LEFT) == 1u);
    static_assert(one_bits(FORMAT_LEFT | FORMAT_WORDBREAK) == 2u);
#if defined(__cpp_lib_is_constant_evaluated) && (!defined(__clang_major__) || (__clang_major__ >= 14))
    static_assert(one_bits(~FORMAT_LEFT) == 15u);
    static_assert(one_bits(~FORMAT_NONE) == 16u);
#endif

    bool RegisterTextFormats()
    {
        FlagSpec<TextFormat>& spec = FlagSpec<TextFormat>::instance();
        spec.insert(FORMAT_NONE,        "FORMAT_NONE");
        spec.insert(FORMAT_VCENTER,     "FORMAT_VCENTER");
        spec.insert(FORMAT_TOP,         "FORMAT_TOP");
        spec.insert(FORMAT_BOTTOM,      "FORMAT_BOTTOM");
        spec.insert(FORMAT_CENTER,      "FORMAT_CENTER");
        spec.insert(FORMAT_LEFT,        "FORMAT_LEFT");
        spec.insert(FORMAT_RIGHT,       "FORMAT_RIGHT");
        spec.insert(FORMAT_NOWRAP,      "FORMAT_NOWRAP");
        spec.insert(FORMAT_WORDBREAK,   "FORMAT_WORDBREAK");
        spec.insert(FORMAT_LINEWRAP,    "FORMAT_LINEWRAP");
        spec.insert(FORMAT_IGNORETAGS,  "FORMAT_IGNORETAGS");
        return true;
    }
    bool dummy = RegisterTextFormats();
}


///////////////////////////////////////
// class GG::Font::Substring
///////////////////////////////////////
#if defined(__cpp_lib_constexpr_string) && (__cpp_lib_constexpr_string >= 201907L) && defined(_MSC_VER) && (_MSC_VER >= 1934)
static_assert(Font::Substring(Font::Substring::EMPTY_STRING).empty());
static_assert(Font::Substring(Font::Substring::EMPTY_STRING).data() == Font::Substring::EMPTY_STRING.data());
#else
const std::string Font::Substring::EMPTY_STRING{};
#endif


namespace {
    constexpr struct U8NextFn {
        template <typename char_iterator_t>
        constexpr uint32_t operator()(char_iterator_t& text_it, char_iterator_t end_it) const
        { return utf8::next(text_it, end_it); }

        // returns character starting at \a text_it and the length of that character in bytes,
        // without modifying \a text_it
        template <typename char_iterator_t>
        constexpr std::pair<uint32_t, std::ptrdiff_t>
        operator()(const char_iterator_t& text_it, const char_iterator_t end_it) const
        {
            char_iterator_t local_it(text_it);
            uint32_t c = operator()(local_it, end_it);
            return {c, std::distance(text_it, local_it)};
        }

        constexpr std::pair<uint32_t, std::ptrdiff_t>
        operator()(const std::string_view sv) const
        { return operator()(sv.begin(), sv.end()); }

        constexpr std::pair<uint32_t, std::ptrdiff_t>
        operator()(const std::string_view sv, std::size_t offset) const
        { return operator()(sv.substr(offset)); }
    } u8next_fn;

    template <typename GlyphMap, typename TextNextFn = U8NextFn>
    CONSTEXPR_FONT void SetTextElementWidths(const std::string& text,
                                             std::vector<Font::TextElement>& text_elements,
                                             std::vector<Font::TextElement>::iterator start,
                                             const GlyphMap& glyphs, X space_width, X tab_pixel_width,
                                             bool expand_tabs = false, X start_x = X0,
                                             const TextNextFn& text_next_fn = u8next_fn)
    {
        X x = start_x;

        // For each TextElement in text_elements starting from start.
        for (auto te_it = start; te_it != text_elements.end(); ++te_it) {
            auto& elem = *te_it;

            // For each character in the TextElement.
            auto text_it = elem.text.begin();
            const auto end_it = elem.text.end();
            elem.widths.reserve(std::distance(text_it, end_it));

            while (text_it != end_it) {
                // Find and set the width of the character glyph.
                const uint32_t c = text_next_fn(text_it, end_it);
                switch (c) {
                case WIDE_NEWLINE:
                case WIDE_CR:
                case WIDE_FF: {
                    elem.widths.push_back(0);
                    break;
                }
                case WIDE_TAB: {
                    const int8_t this_tab_width = static_cast<int8_t>(Value(
                        expand_tabs ? (((x / tab_pixel_width) + 1) * tab_pixel_width - x) : space_width
                    ));
                    elem.widths.push_back(this_tab_width);
                    x += this_tab_width;
                    break;
                }
                default: [[likely]] {
                    auto it = glyphs.find(c);
                    // use a space when an unrendered glyph is requested (the
                    // space chararacter is always renderable)
                    const int8_t this_glyph_width = (it != glyphs.end()) ?
                        it->second.advance : static_cast<int8_t>(Value(space_width));
                    elem.widths.push_back(this_glyph_width);
                    x += this_glyph_width;
                }
                }
            }
        }
    }

    template <typename GlyphMap, typename TextNextFn = U8NextFn>
    CONSTEXPR_FONT void SetTextElementWidths(const std::string& text,
                                             std::vector<Font::TextElement>& text_elements,
                                             const GlyphMap& glyphs, X space_width, X tab_pixel_width,
                                             bool expand_tabs, const TextNextFn& text_next_fn = u8next_fn)

    {
        if (text.empty() || text_elements.empty())
            return;
        SetTextElementWidths(text, text_elements, text_elements.begin(), glyphs,
                             space_width, tab_pixel_width, expand_tabs, X0, text_next_fn);
    }
}


namespace {
    [[nodiscard]]
#if defined(__cpp_lib_is_constant_evaluated) && (!defined(__clang_major__) || (__clang_major__ >= 14))
    constexpr
#endif
    Flags<TextFormat> ValidateFormat(Flags<TextFormat> format) noexcept
    {
        // correct any disagreements in the format flags
        uint8_t dup_ct = 0;   // duplication count
        if (format & FORMAT_LEFT) ++dup_ct;
        if (format & FORMAT_RIGHT) ++dup_ct;
        if (format & FORMAT_CENTER) ++dup_ct;
        if (dup_ct != 1) {   // exactly one must be picked; when none or multiples are picked, use FORMAT_LEFT by default
            format &= ~(FORMAT_RIGHT | FORMAT_CENTER);
            format |= FORMAT_LEFT;
        }
        uint8_t dup_ct2 = 0;
        if (format & FORMAT_TOP) ++dup_ct2;
        if (format & FORMAT_BOTTOM) ++dup_ct2;
        if (format & FORMAT_VCENTER) ++dup_ct2;
        if (dup_ct2 != 1) {   // exactly one must be picked; when none or multiples are picked, use FORMAT_TOP by default
            format &= ~(FORMAT_BOTTOM | FORMAT_VCENTER);
            format |= FORMAT_TOP;
        }
        if ((format & FORMAT_WORDBREAK) && (format & FORMAT_LINEWRAP))   // only one of these can be picked; FORMAT_WORDBREAK overrides FORMAT_LINEWRAP
            format &= ~FORMAT_LINEWRAP;

        return format;
    }
#if defined(__cpp_lib_is_constant_evaluated) && (!defined(__clang_major__) || (__clang_major__ >= 14))
    static_assert(ValidateFormat(FORMAT_NONE) == (FORMAT_LEFT | FORMAT_TOP));
    static_assert(ValidateFormat(FORMAT_LEFT) == (FORMAT_LEFT | FORMAT_TOP));
    static_assert(ValidateFormat(FORMAT_LEFT | FORMAT_WORDBREAK) == (FORMAT_LEFT | FORMAT_TOP | FORMAT_WORDBREAK));
    static_assert(ValidateFormat(FORMAT_RIGHT | FORMAT_CENTER | FORMAT_VCENTER) == (FORMAT_LEFT | FORMAT_VCENTER));
    static_assert(ValidateFormat(FORMAT_WORDBREAK | FORMAT_LINEWRAP) == (FORMAT_LEFT | FORMAT_TOP | FORMAT_WORDBREAK));
#endif


    CONSTEXPR_FONT void AddNewline(X& x, bool& last_line_of_curr_just, Font::LineVec& line_data,
                                   const Alignment orig_just)
    {
        const auto new_just = (last_line_of_curr_just || line_data.empty()) ?
            orig_just : line_data.back().justification;
        line_data.emplace_back(new_just);
        last_line_of_curr_just = false;
        x = X0;
    }

    template <typename TextNextFn = U8NextFn>
    CONSTEXPR_FONT void AddWhitespace(X& x,
                                      const Font::Substring elem_text,
                                      const std::vector<int8_t>& elem_widths,
                                      const X box_width, const bool linewrap,
                                      const std::size_t glyphs_per_line_estimate,
                                      Font::LineVec& line_data,
                                      bool& last_line_of_curr_just, const Alignment orig_just,
                                      const StrSize original_string_offset, CPSize& code_point_offset,
                                      std::vector<Font::TextTag>& pending_formatting_tags,
                                      const TextNextFn& text_next_fn)
    {
        const auto get_dest_char_data =
            [&line_data, &last_line_of_curr_just, orig_just, glyphs_per_line_estimate]
            (bool on_new_line) -> auto&
        {

            if (on_new_line || line_data.empty()) {
                const auto new_just = (last_line_of_curr_just || line_data.empty()) ?
                    orig_just : line_data.back().justification;
                line_data.emplace_back(new_just).glyph_data.reserve(glyphs_per_line_estimate);
                last_line_of_curr_just = false;
            }
            return line_data.back().glyph_data;
        };

        const auto begin_it = elem_text.begin();
        const auto end_it = elem_text.end();
        auto it = begin_it;

        bool have_tags_to_pass = !pending_formatting_tags.empty();

        for (const auto& glyph_width : elem_widths) {
            if (it == end_it) [[unlikely]] {
#if defined(__cpp_lib_is_constant_evaluated) && (!defined(__clang_major__) || (__clang_major__ >= 14))
                if (!std::is_constant_evaluated()) {
                    std::cerr << "reached end of text before end of widths...\ntext: \"" << elem_text
                              << "\" widths:";
                    for (const auto& width : elem_widths)
                        std::cout << " " << static_cast<int16_t>(width);
                    std::cerr << "\n";
                }
#endif
                break;
            }
            const StrSize char_str_index{static_cast<std::size_t>(std::distance(begin_it, it))}; // char-byte index for start of glyph
            const uint32_t c = text_next_fn(it, end_it); // advances it to next glyph
            const StrSize next_char_str_index{static_cast<std::size_t>(std::distance(begin_it, it))}; // char-byte index for start of next glyph
            const StrSize char_str_size{next_char_str_index - char_str_index}; // char-bytes for glyph

            const auto next_x = x + glyph_width;
            const bool move_down = linewrap && (box_width < next_x) && (x != X0);
            x = move_down ? X{glyph_width} : next_x; // x is the furthest-right extent of the text element

            ++code_point_offset;

            auto& dest_char_data = get_dest_char_data(move_down);
            if (have_tags_to_pass) {
                // add any passed-in tags to first added GlyphData
                have_tags_to_pass = false;
                dest_char_data.emplace_back(c, x, original_string_offset + char_str_index, char_str_size,
                                            code_point_offset, std::move(pending_formatting_tags));
                pending_formatting_tags.clear();

            } else [[likely]] {
                dest_char_data.emplace_back(c, x, original_string_offset + char_str_index,
                                            char_str_size, code_point_offset);
            }
        }
    }

    constexpr auto sum = [](const auto& widths) -> X {
        X rv = X0;
        for (const auto& w : widths)
            rv += w;
        return rv;
    };

    template <typename TextNextFn = U8NextFn>
    CONSTEXPR_FONT void AddTextWordbreak(X& x, Font::Substring element_text,
                                         const std::vector<int8_t>& element_widths,
                                         const Flags<TextFormat> format, const X box_width,
                                         Font::LineVec& line_data,
                                         bool& last_line_of_curr_just, const Alignment orig_just,
                                         const StrSize original_string_offset, CPSize& code_point_offset,
                                         std::vector<Font::TextTag>& pending_formatting_tags,
                                         const TextNextFn& text_next_fn)
    {
        // if the text "word" overruns this line, and isn't alone on
        // this line, move it down to the next line.
        // or if there is no line yet, ensure there is one
        if (line_data.empty() || (x != X0 && box_width < x + sum(element_widths))) {
            const auto new_just = (last_line_of_curr_just || line_data.empty()) ?
                orig_just : line_data.back().justification;
            line_data.emplace_back(new_just);
            last_line_of_curr_just = false;
            x = X0;
        }
        auto& last_glyph_data = line_data.back().glyph_data;
        last_glyph_data.reserve(element_text.size());
        const auto first_added_glyph_idx = last_glyph_data.size();

        const auto start_it = element_text.begin();
        auto it = start_it;
        const auto end_it = element_text.end();

        std::size_t j = 0;
        while (it != end_it) {
            const StrSize str_index{static_cast<std::size_t>(std::distance(start_it, it))};
            const uint32_t c = text_next_fn(it, end_it);
            const StrSize str_size{std::distance(start_it, it) - Value(str_index)};

            if (j < element_widths.size())
                x += element_widths[j]; // x is the furthest-right extent of the text element

            last_glyph_data.emplace_back(c, x, original_string_offset + str_index,
                                         str_size, code_point_offset);

            ++j;
            ++code_point_offset;
        }

        if (!pending_formatting_tags.empty() && first_added_glyph_idx < last_glyph_data.size()) {
            // put passed-in tags onto first added CharData
            last_glyph_data[first_added_glyph_idx].SetTags(std::move(pending_formatting_tags));
            pending_formatting_tags.clear();
        }
    }

    template <typename TextNextFn = U8NextFn>
    CONSTEXPR_FONT void AddTextNoWordbreak(X& x, Font::Substring element_text,
                                           const std::vector<int8_t>& element_widths,
                                           const Flags<TextFormat> format,
                                           const X box_width, Font::LineVec& line_data,
                                           bool& last_line_of_curr_just, const Alignment orig_just,
                                           const StrSize original_string_offset, CPSize& code_point_offset,
                                           std::vector<Font::TextTag>& pending_formatting_tags,
                                           const TextNextFn& text_next_fn)
    {
        // ensure there is a line to add text into
        if (line_data.empty()) {
            x = X0;
            line_data.emplace_back(orig_just);
            last_line_of_curr_just = false;
        }
        // get vector of char data to insert into
        auto& last_line_data = line_data.back();
        auto& last_glyph_data = last_line_data.glyph_data;
        last_glyph_data.reserve(element_text.size());
        const auto first_added_glyph_idx = last_glyph_data.size();

        const auto start_it = element_text.begin();
        auto it = start_it;
        const auto end_it = element_text.end();

        std::size_t j = 0u;
        while (it != end_it) {
            // get string index and size of next text element
            const StrSize str_index{static_cast<std::size_t>(std::distance(start_it, it))};
            const uint32_t c = text_next_fn(it, end_it);
            const StrSize str_size{std::distance(start_it, it) - Value(str_index)};

            // if the char overruns this line, and isn't alone on this
            // line, move it down to the next line
            const int8_t width_j = (j < element_widths.size() ? element_widths[j] : 0);
            const bool move_down = (format & FORMAT_LINEWRAP) && (box_width < x + width_j) && (x != X0);
            x = move_down ? X{width_j} : (x + width_j); // x is the furthest-right extent of the text element

            last_glyph_data.emplace_back(c, x, original_string_offset + str_index,
                                         str_size, code_point_offset);

            if (move_down && last_line_of_curr_just) {
                last_line_data.justification = orig_just;
                last_line_of_curr_just = false;
            }

            ++j;
            ++code_point_offset;
        }

        if (!pending_formatting_tags.empty() && first_added_glyph_idx < last_glyph_data.size()) {
            // put passed-in tags onto first added GlyphData
            last_glyph_data[first_added_glyph_idx].SetTags(std::move(pending_formatting_tags));
            pending_formatting_tags.clear();
        }
    }

    template <typename TextNextFn = U8NextFn>
    CONSTEXPR_FONT void AddText(X& x, const Font::TextElement& elem, const Flags<TextFormat> format,
                                const X box_width, Font::LineVec& line_data,
                                bool& last_line_of_curr_just, const Alignment orig_just,
                                const StrSize original_string_offset, CPSize& code_point_offset,
                                std::vector<Font::TextTag>& pending_formatting_tags,
                                const TextNextFn& text_next_fn)
    {
        if (format & FORMAT_WORDBREAK) {
            AddTextWordbreak(x, elem.text, elem.widths,
                             format, box_width, line_data, last_line_of_curr_just,
                             orig_just, original_string_offset, code_point_offset,
                             pending_formatting_tags, text_next_fn);
        } else {
            AddTextNoWordbreak(x, elem.text, elem.widths,
                               format, box_width, line_data, last_line_of_curr_just,
                               orig_just, original_string_offset, code_point_offset,
                               pending_formatting_tags, text_next_fn);
        }
    }

    template <typename TextNextFn = U8NextFn>
    CONSTEXPR_FONT void AddOpenTag(const Font::TextElement& elem, Alignment& justification,
                                   bool& last_line_of_curr_just, CPSize& code_point_offset,
                                   std::vector<Font::TextTag>& pending_formatting_tags)
    {
        if (elem.tag_name == Font::ALIGN_LEFT_TAG)
            justification = ALIGN_LEFT;
        else if (elem.tag_name == Font::ALIGN_CENTER_TAG)
            justification = ALIGN_CENTER;
        else if (elem.tag_name == Font::ALIGN_RIGHT_TAG)
            justification = ALIGN_RIGHT;
        else
            pending_formatting_tags.push_back(elem);
        last_line_of_curr_just = false;
        code_point_offset += elem.CodePointSize();
    }

    template <typename TextNextFn = U8NextFn>
    CONSTEXPR_FONT void AddCloseTag(const Font::TextElement& elem, const Alignment justification,
                                    bool& last_line_of_curr_just, CPSize& code_point_offset,
                                    std::vector<Font::TextTag>& pending_formatting_tags)
    {
        if ((elem.tag_name == Font::ALIGN_LEFT_TAG && justification == ALIGN_LEFT) ||
            (elem.tag_name == Font::ALIGN_CENTER_TAG && justification == ALIGN_CENTER) ||
            (elem.tag_name == Font::ALIGN_RIGHT_TAG && justification == ALIGN_RIGHT))
        {
            last_line_of_curr_just = true;
        } else {
            pending_formatting_tags.push_back(elem);
        }
        code_point_offset += elem.CodePointSize();
    }

    template <typename TextNextFn = U8NextFn>
    CONSTEXPR_FONT auto AssembleLineData(Flags<TextFormat> format, X box_width, int8_t space_width,
                                         const std::vector<Font::TextElement>& text_elements,
                                         const TextNextFn& text_next_fn = u8next_fn)
    {
        format = ValidateFormat(format); // may modify format

        using TextTag = Font::TextTag;

        const std::size_t glyphs_per_line_estimate = static_cast<std::size_t>(
            std::max<int32_t>(1, Value(box_width)) / std::max<int8_t>(1, space_width));

        const Alignment orig_just =
            (format & FORMAT_LEFT) ? ALIGN_LEFT :
            (format & FORMAT_CENTER) ? ALIGN_CENTER :
            (format & FORMAT_RIGHT) ? ALIGN_RIGHT : ALIGN_NONE;
        bool last_line_of_curr_just = false; // is this the last line of the current justification? (for instance when a </right> tag is encountered)

        Font::LineVec line_data;
        if (!text_elements.empty()) {
            line_data.reserve(text_elements.size()); // probably an overallocation
            line_data.emplace_back(orig_just);
        }

        X x = X0; // right extent of previously-added glyph, and potential x-position of next glyph or space
        // the position within the original string of the current TextElement
        StrSize original_string_offset(S0);
        // the index of the first code point of the current TextElement
        CPSize code_point_offset(CP0);
        std::vector<TextTag> pending_formatting_tags;
        pending_formatting_tags.reserve(2);

        for (const auto& elem : text_elements) {
            switch (elem.Type()) {
            case TextTag::TextElementType::NEWLINE:
                AddNewline(x, last_line_of_curr_just, line_data, orig_just);
                break;
            case TextTag::TextElementType::WHITESPACE:
                AddWhitespace(x, elem.text, elem.widths, box_width, format & FORMAT_LINEWRAP,
                              glyphs_per_line_estimate,
                              line_data, last_line_of_curr_just, orig_just, original_string_offset,
                              code_point_offset, pending_formatting_tags, text_next_fn);
                break;
            case TextTag::TextElementType::TEXT:
                AddText(x, elem, format, box_width, line_data, last_line_of_curr_just, orig_just,
                        original_string_offset, code_point_offset, pending_formatting_tags, text_next_fn);
                break;
            case TextTag::TextElementType::OPEN_TAG:
                AddOpenTag(elem, line_data.back().justification, last_line_of_curr_just,
                           code_point_offset, pending_formatting_tags);
                break;
            case TextTag::TextElementType::CLOSE_TAG:
                AddCloseTag(elem, line_data.back().justification, last_line_of_curr_just,
                            code_point_offset, pending_formatting_tags);
                break;
            }
            original_string_offset += elem.StringSize();
        }
        // disregard the final pending formatting tag, if any, since this is the
        // end of the text, and so it cannot have any effect

        return line_data;
    }
}

///////////////////////////////////////
// Free Functions
///////////////////////////////////////
std::ostream& GG::operator<<(std::ostream& os, Font::Substring substr)
{
    std::ostream_iterator<char> out_it(os);
    std::copy(substr.begin(), substr.end(), out_it);
    return os;
}

namespace {
    CONSTEXPR_FONT CPSize GlyphIndexInLines(
        std::size_t line_idx, CPSize glyph_index, const Font::LineVec& line_data)
    {
        const auto num_lines = line_data.size();
        CPSize retval = CP0;
        if (line_data.empty() || (num_lines == 1u && line_data.front().Empty()))
            return retval; // no text

        // sum line glyph counts before the target row
        for (std::size_t loop_line_idx = 0u; loop_line_idx < line_idx && loop_line_idx < num_lines; ++loop_line_idx)
            retval += line_data.at(loop_line_idx).glyph_data.size();

        if (line_idx >= num_lines)
            return retval; // 

        // add glyphs for target row: lesser of number of glyphs in row and requested glyph index
        const auto& line_chars = line_data.at(line_idx).glyph_data;
        retval += std::min(glyph_index, CPSize(line_chars.size()));

        return retval;
    }
}

CPSize GG::GlyphIndexOfLineAndGlyph(std::size_t line_idx, CPSize glyph_index, const Font::LineVec& line_data)
{ return GlyphIndexInLines(line_idx, glyph_index, line_data); }


namespace {
    CONSTEXPR_FONT CPSize CodePointIndexFromLineAndGlyphInLines(
        std::size_t line_index, CPSize glyph_index, const Font::LineVec& line_data)
    {
        if (line_data.size() <= line_index) {
            // requested line is not present
            // return one past the last code point in the last non-empty line
            auto it = line_data.rbegin();
            auto end_it = line_data.rend();
            while (it != end_it) {
                if (!it->glyph_data.empty())
                    return it->glyph_data.back().code_point_index + CP1;
                ++it;
            }

        } else if (Value(glyph_index) < line_data.at(line_index).glyph_data.size()) {
            // requested line and glyph index are valid
            return line_data.at(line_index).glyph_data.at(Value(glyph_index)).code_point_index;

        } else {
            // requested line is OK but requested glyph is not present on that line.
            // return the last code point in the next prior non-empty line
            auto it = line_data.rbegin() + (line_data.size() - 1 - line_index);
            auto end_it = line_data.rend();
            while (it != end_it) {
                if (!it->glyph_data.empty())
                    return it->glyph_data.back().code_point_index + CP1;
                ++it;
            }
        }

        return CP0;
    }
}

CPSize GG::CodePointIndexOfLineAndGlyph(
    std::size_t line_index, CPSize glyph_index, const Font::LineVec& line_data)
{ return CodePointIndexFromLineAndGlyphInLines(line_index, glyph_index, line_data); }

namespace {
  /** Returns the code point index (CPI) after the previous glyph to the glyph at \a glyph_index.
    *
    * Ranges of glyphs are specified [closed, open) eg. [1, 3) includes glyphs
    * 1 and 2, but not the 3rd glyph. If finding the corresponding CPI range,
    * for the end glyph, the result should not include any CPI after the end of
    * the second to last glyph, even if there are non-glyph code points between them.
    *
    * For example, "ab<i>c" has glyphs at CPIs 0 (a), 1 (b), and 5 (c) and also has
    * non-glyph (ie. tag) CPIs 2 (<), 3 (i), and 4 (>). If just getting the CPI for
    * the starts of glyphs, the end glyph would start at code point 5 (c), but the
    * CPI after the last glyph included in the range is actually 2 (<). */
    CONSTEXPR_FONT CPSize CodePointIndexAfterPreviousGlyphInLines(
        std::size_t line_index, CPSize glyph_index, const Font::LineVec& line_data)
    {
        if (glyph_index == CP0 && line_index == 0)
            return CP0; // there is no prior glyph, so just use the first code point, which will be before any tags that affect the first glyph

        if (line_data.size() <= line_index) // requested line is not present; return one past the last code point in the last non-empty line
            return CodePointIndexFromLineAndGlyphInLines(line_index, glyph_index, line_data);

        const auto& cds = line_data.at(line_index).glyph_data;

        if (glyph_index == CP0 || cds.empty()) {
            // get glyph at the end of the next previous non-empty line
            auto it = line_data.rbegin() + (line_data.size() - 1 - (line_index-1));
            const auto end_it = line_data.rend();
            while (it != end_it) {
                const auto& cd = it->glyph_data;
                if (cd.empty()) {
                    ++it; // keep searching
                    continue;
                }
                return cd.back().code_point_index + CP1; // code point immediately after prior glyph
            }
            return CP0; // there is no prior glyph, so just use the first code point, which will be before any tags that affect the first glyph
        }

        if (Value(glyph_index) >= cds.size()) // line is present but requested glyph is past end of that line, return one past end of line
            return cds.back().code_point_index + CP1;

        // line is present and glyph is present and is not the first glyph in the line
        // return one past code point of previous glyph in the line
        return cds.at(Value(glyph_index - CP1)).code_point_index + CP1;
    }
}

CPSize GG::CodePointIndexAfterPreviousGlyph(
    std::size_t line_index, CPSize glyph_index, const Font::LineVec& line_data)
{ return CodePointIndexAfterPreviousGlyphInLines(line_index, glyph_index, line_data); }


namespace {
    // returns the line and code point index within that line, where
    // code point index \a cp_index is.
    // line is selected by comparing \a cp_index to the code point indices
    // of the first and last glyphs of the line.
    // the index with the line is determined by subtracting the starting
    // index of the first glyph of the line.
    CONSTEXPR_FONT std::pair<std::size_t, CPSize>
    LineIndexAndCPIndexFromCodePointInLines(CPSize cp_index, const Font::LineVec& line_data)
    {
        for (std::size_t i = 0; i < line_data.size(); ++i) {
            const auto& line_glyph_data = line_data.at(i).glyph_data;
            if (!line_glyph_data.empty() &&
                line_glyph_data.front().code_point_index <= cp_index &&
                cp_index <= line_glyph_data.back().code_point_index)
            {
                return {i, cp_index - line_glyph_data.front().code_point_index};
            }
        }
        return {std::numeric_limits<std::size_t>::max(), INVALID_CP_SIZE};
    }


#if defined(__cpp_lib_constexpr_string) && (__cpp_lib_constexpr_string >= 201907L)
    // for constexpr test purposes
    constexpr struct DummyGlyphMap {
        const struct {
            uint32_t first = 0;
            Font::Glyph second{Pt0, Pt{X{3}, Y{6}}, 0, 0, 4, X{6}, Y{8}};
        } value{};
        constexpr auto* find(uint32_t) const noexcept { return std::addressof(value); }
        constexpr decltype(value)* end() const noexcept { return nullptr; }
    } dummy_glyph_map;

    static_assert(dummy_glyph_map.find(0)->second.advance == 4);


    // text with all single-byte chars including whitespace
    constexpr std::string_view all_ascii_sv = "!Ascii\tX   Y";
    using cdp = std::pair<uint32_t, std::ptrdiff_t>;
    static_assert(u8next_fn(all_ascii_sv) == cdp('!', 1));
    static_assert(u8next_fn(all_ascii_sv, 1) == cdp('A', 1));

#  if defined(__cpp_lib_constexpr_vector)
    CONSTEXPR_FONT std::vector<Font::TextElement>
    ElementsForASCIIText(const std::string& text, bool expand_tabs)
    {
        std::vector<Font::TextElement> elems;
        elems.emplace_back(Font::Substring(text, 0u, 6u));
        elems.emplace_back(Font::Substring(text, 6u, 7u), Font::TextElement::TextElementType::WHITESPACE);
        elems.emplace_back(Font::Substring(text, 7u, 8u));
        elems.emplace_back(Font::Substring(text, 8u, 11u), Font::TextElement::TextElementType::WHITESPACE);
        elems.emplace_back(Font::Substring(text, 11u, 12u));

        SetTextElementWidths(text, elems, dummy_glyph_map, X{4}, X{8*4}, expand_tabs, u8next_fn);
        return elems;
    }


    // compares length and contents
    constexpr auto check_eq = [](const auto& lhs, const auto& rhs) -> bool {
        if (lhs.size() != rhs.size())
            return false;
        for (std::size_t idx = 0; idx < lhs.size(); ++idx)
            if (lhs[idx] != static_cast<std::decay_t<decltype(lhs[0])>>(rhs[idx]))
                return false;
        return true;
    };


    constexpr auto test_ascii_whitespace_elem_widths = [](bool expand_tabs)
    {
        const std::string text(all_ascii_sv);
        const auto elems = ElementsForASCIIText(text, expand_tabs);
        std::array<std::pair<std::size_t, int8_t>, 12> elem_widths{};
        std::size_t next_idx = 0u;
        for (std::size_t elem_idx = 0u; elem_idx < elems.size(); ++elem_idx)
            for (auto& width : elems[elem_idx].widths)
                elem_widths[next_idx++] = std::pair{elem_idx, width};
        return elem_widths;
    };
    static_assert(check_eq(test_ascii_whitespace_elem_widths(false),
                           std::array<std::pair<std::size_t, int8_t>, 12>{{
        {0,4}, {0,4}, {0,4}, {0,4},  {0,4}, {0,4}, {1,4}, {2,4},  {3,4}, {3,4}, {3,4}, {4,4}
    }}));
    static_assert(check_eq(test_ascii_whitespace_elem_widths(true),
                           std::array<std::pair<std::size_t, int8_t>, 12>{{
        {0,4}, {0,4}, {0,4}, {0,4},  {0,4}, {0,4}, {1,8}, {2,4},  {3,4}, {3,4}, {3,4}, {4,4}
    }}));

    // tests line data for ascii text with whitespace
    constexpr auto test_ascii_whitespace_line_data = [](X box_width, Flags<TextFormat> fmt)
    {
        const std::string text(all_ascii_sv);
        const auto elems = ElementsForASCIIText(text, fmt & FORMAT_LEFT);
        return AssembleLineData(fmt, box_width, 4u, elems, u8next_fn);
    };
    // different horizontal line widths require different numbers of lines to lay out
    static_assert(test_ascii_whitespace_line_data(X{9999}, FORMAT_LEFT | FORMAT_WORDBREAK).size() == 1u);
    static_assert(test_ascii_whitespace_line_data(X{32}, FORMAT_LEFT | FORMAT_WORDBREAK).size() == 2u);
    static_assert(test_ascii_whitespace_line_data(X1, FORMAT_LEFT | FORMAT_WORDBREAK).size() == 3u);
    static_assert(test_ascii_whitespace_line_data(X1, FORMAT_LEFT | FORMAT_WORDBREAK)[0].glyph_data.size() == 7u);
    // format affects layout
    static_assert(test_ascii_whitespace_line_data(X{9999}, FORMAT_NONE).size() == 1u);
    static_assert(test_ascii_whitespace_line_data(X{9999}, FORMAT_NONE)[0].glyph_data.size() == 12u);
    static_assert(test_ascii_whitespace_line_data(X1, FORMAT_NONE)[0].glyph_data.size() == 12u);
    static_assert(test_ascii_whitespace_line_data(X0, FORMAT_NONE)[0].glyph_data.size() == 12u);


    // check for tabs being handled with variable element widths
    template <std::size_t line_idx = 0u, X box_width = X{9999}>
    constexpr auto get_ascii_line_widths = [](Flags<TextFormat> fmt) {
        std::array<int32_t, 12> arr{};
        const auto line_data = test_ascii_whitespace_line_data(box_width, fmt);
        const auto& line0cd = line_data[line_idx].glyph_data;
        int32_t prev_extent = 0;
        for (std::size_t idx = 0; idx < line0cd.size(); ++idx) {
            int32_t extent = Value(line0cd[idx].extent);
            arr[idx] = extent - prev_extent;
            prev_extent = extent;
        }
        return arr;
    };

    // just the tab character should be wider
    constexpr auto line0_w9999_left_widths = get_ascii_line_widths<>(FORMAT_LEFT);
    static_assert(check_eq(line0_w9999_left_widths, std::array<int32_t, 12>{4,4,4,4, 4,4,8,4, 4,4,4,4}));

    // all characters should be same size
    constexpr auto line0_w9999_widths = get_ascii_line_widths<>(FORMAT_NONE);
    static_assert(check_eq(line0_w9999_widths, std::array<int32_t, 12>{4,4,4,4, 4,4,4,4, 4,4,4,4}));

    // extracts glyph_data string indices from one line stores as chars in an oversized array
    template <std::size_t line_idx, X box_width>
    constexpr auto get_ascii_line_arr = []() {
        std::array<std::string_view::value_type, 16u> arr{};
        constexpr auto fmt = FORMAT_LEFT | FORMAT_WORDBREAK;
        const auto glyph_data = test_ascii_whitespace_line_data(box_width, fmt)[line_idx].glyph_data;
        for (std::size_t i = 0; i < glyph_data.size(); ++i)
            arr[i] = all_ascii_sv[Value(glyph_data[i].string_index)];
        return arr;
    };

    // layout with 9999 horizontal line width
    constexpr auto arr0x9999 = get_ascii_line_arr<0, X{9999}>(); // !Ascii\tX   Y
    static_assert(check_eq(std::string_view{arr0x9999.data()}, all_ascii_sv));

    // layout with 32 horizontal line width
    constexpr auto arr0x32 = get_ascii_line_arr<0, X{8*4}>(); // !Ascii\t
    constexpr std::string_view arr0x32sv{arr0x32.data()};
    static_assert(arr0x32sv.size() == 7u && check_eq(arr0x32sv, std::string_view{"!Ascii\t"}));
    constexpr auto arr1x32 = get_ascii_line_arr<1, X{8*4}>(); // X   Y
    constexpr std::string_view arr1x32sv{arr1x32.data()};
    static_assert(arr1x32sv.size() == 5u && check_eq(arr1x32sv, std::string_view{"X   Y"}));

    // layout with 1 horizontal line width
    constexpr auto arr0x1 = get_ascii_line_arr<0, X1>();
    constexpr std::string_view arr0x1sv{arr0x1.data()};
    static_assert(arr0x1sv.size() == 7u && check_eq(arr0x1sv, std::string_view{"!Ascii\t"}));
    constexpr auto arr1x1 = get_ascii_line_arr<1, X1>();
    constexpr std::string_view arr1x1sv{arr1x1.data()};
    static_assert(arr1x1sv.size() == 4u && check_eq(arr1x1sv, std::string_view{"X   "}));
    constexpr auto arr2x1 = get_ascii_line_arr<2, X1>();
    constexpr std::string_view arr2x1sv{arr2x1.data()};
    static_assert(arr2x1sv.size() == 1u && arr2x1sv.front() == 'Y');
#  endif


    // text with multi-byte chars
#  if defined(__cpp_lib_char8_t)
    constexpr std::u8string_view long_chars = u8"αbåオ🠞و";
    constexpr auto long_chars_arr = []() {
        std::array<std::string_view::value_type, long_chars.size()> retval{};
        for (std::size_t idx = 0; idx < retval.size(); ++idx)
            retval[idx] = long_chars[idx];
        return retval;
    }();
    constexpr std::string_view long_chars_sv(long_chars_arr.data(), long_chars_arr.size());
#  else
    constexpr std::string_view long_chars_sv = u8"αbåオ🠞و";
    constexpr auto long_chars_arr = []() {
        std::array<std::string_view::value_type, long_chars_sv.size()> retval{};
        for (std::size_t idx = 0; idx < retval.size(); ++idx)
            retval[idx] = long_chars_sv[idx];
        return retval;
    }();
#  endif

#  if defined(__cpp_lib_constexpr_vector)
    // creates a single 
    CONSTEXPR_FONT std::vector<Font::TextElement> TextElementForOneSubstring(const std::string& text)
    {
        std::vector<Font::TextElement> elems;
        elems.emplace_back(Font::Substring{text, 0, static_cast<ptrdiff_t>(text.size())});
        SetTextElementWidths(text, elems, dummy_glyph_map, X{4}, X{8*4}, false, u8next_fn);
        return elems;
    }
#  endif

    constexpr std::array<uint8_t, 14> long_chars_as_uint8_expected{
        0xCE, 0xB1,   'b',   0xC3, 0xA5,   0xE3, 0x82, 0xAA,   0xF0, 0x9F, 0xA0, 0x9E,   0xD9, 0x88};

    static_assert(check_eq(long_chars_arr, long_chars_as_uint8_expected));

    constexpr std::array<cdp, 6> long_chars_as_uint32_t_and_length_expected{{
        {0x3B1, 2}, {'b', 1}, {0xE5, 2}, {0x30AA, 3}, {0x1F81E, 4}, {0x648, 2}}};
    constexpr std::array<cdp, 6> long_chars_as_uint32_t_and_length_extracted{{
        u8next_fn(long_chars_sv), u8next_fn(long_chars_sv.substr(2)), u8next_fn(long_chars_sv.substr(3)),
        u8next_fn(long_chars_sv.substr(5)), u8next_fn(long_chars_sv.substr(8)), u8next_fn(long_chars_sv.substr(12))}};
    static_assert(check_eq(long_chars_as_uint32_t_and_length_expected, long_chars_as_uint32_t_and_length_extracted));

#  if defined(__cpp_lib_constexpr_vector)
    // tests getting line and code point index in line from overall code point index text with multi-byte chars
    constexpr auto test_multibyte_cpidx_to_line_and_cp = []() {
        const std::string text(long_chars_sv);
        const auto elems = TextElementForOneSubstring(text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        const auto c_to_l_and_c = [line_data](CPSize c_idx) { return LineIndexAndCPIndexFromCodePointInLines(c_idx, line_data); };

        return std::array{
            c_to_l_and_c(CPSize{0}), c_to_l_and_c(CPSize{1}),
            c_to_l_and_c(CPSize{2}), c_to_l_and_c(CPSize{3}),
            c_to_l_and_c(CPSize{4}), c_to_l_and_c(CPSize{5}),
            c_to_l_and_c(CPSize{6}), c_to_l_and_c(CPSize{7})
        };
    }();

    constexpr std::array<std::pair<std::size_t, CPSize>, 8> test_multibyte_line_and_cp_expected{{
        {0u, CPSize{0}}, {0u, CPSize{1}},
        {0u, CPSize{2}}, {0u, CPSize{3}},
        {0u, CPSize{4}}, {0u, CPSize{5}},
        {std::numeric_limits<std::size_t>::max(), INVALID_CP_SIZE}, {std::numeric_limits<std::size_t>::max(), INVALID_CP_SIZE}
    }};

    static_assert(test_multibyte_cpidx_to_line_and_cp == test_multibyte_line_and_cp_expected);
#  endif


    // text with multi-byte chars and combining and non-combing accents
#  if defined(__cpp_lib_char8_t)
    constexpr std::u8string_view accute_2_ways = u8"a\u0301á";
    constexpr auto accute_2_ways_arr = []() {
        std::array<std::string_view::value_type, accute_2_ways.size()> retval{};
        for (std::size_t idx = 0; idx < retval.size(); ++idx)
            retval[idx] = accute_2_ways[idx];
        return retval;
    }();
    constexpr std::string_view accute_2_ways_sv(accute_2_ways_arr.data(), accute_2_ways_arr.size());
#  else
    constexpr std::string_view accute_2_ways_sv = u8"a\u0301á";
    constexpr auto accute_2_ways_arr = []() {
        std::array<std::string_view::value_type, accute_2_ways_sv.size()> retval{};
        for (std::size_t idx = 0; idx < retval.size(); ++idx)
            retval[idx] = accute_2_ways_sv[idx];
        return retval;
    }();
#  endif

    constexpr std::array<uint8_t, 5> accute_2_ways_as_uint8_expected{'a', 0xCC, 0x81, 0xC3, 0xA1};

    static_assert(check_eq(accute_2_ways_arr, accute_2_ways_as_uint8_expected));

    constexpr std::array<cdp, 3> accute_2_ways_as_uint32_t_and_length_expected{{{'a', 1}, {0x301, 2}, {0xE1, 2}}};
    constexpr std::array<cdp, 3> accute_2_ways_as_uint32_t_and_length_extracted{{
            u8next_fn(accute_2_ways_sv), u8next_fn(accute_2_ways_sv.substr(1)), u8next_fn(accute_2_ways_sv.substr(3))}};
    static_assert(check_eq(accute_2_ways_as_uint32_t_and_length_expected, accute_2_ways_as_uint32_t_and_length_extracted));

    constexpr auto combinig_accute_sv = accute_2_ways_sv.substr(0,3);
    static_assert(combinig_accute_sv.size() == 3);
    static_assert(u8next_fn(combinig_accute_sv).second == 3);
    static_assert(u8next_fn(combinig_accute_sv).first == 0xE1);
    constexpr auto noncombining_accute_sv = accute_2_ways_sv.substr(3);
    static_assert(noncombining_accute_sv.size() == 2);
    static_assert(u8next_fn(noncombining_accute_sv).second)
    static_assert(u8next_fn(noncombinig_accute_sv).first == 0xE1);



#  if defined(__cpp_lib_constexpr_vector)
    

    constexpr auto glyph_data_for_2_ways_sz = []() {
        const std::string text(accute_2_ways_sv);
        const auto elems = TextElementForOneSubstring(text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);
        return line_data.size();
    }();
    static_assert(glyph_data_for_2_ways_sz == 1); // should be 2


    // tests getting line and code point index in line from overall code point index text
    // with single code-point and combining accents.
    constexpr auto test_2_ways_cpidx_to_line_and_cp = []() {
        const std::string text(accute_2_ways_sv);
        const auto elems = TextElementForOneSubstring(text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        const auto c_to_l_and_c = [line_data](CPSize c_idx) { return LineIndexAndCPIndexFromCodePointInLines(c_idx, line_data); };

        return std::array{
            c_to_l_and_c(CPSize{0}), c_to_l_and_c(CPSize{1}), c_to_l_and_c(CPSize{2}), c_to_l_and_c(CPSize{3})
        };
    }();

    constexpr std::array<std::pair<std::size_t, CPSize>, 4> test_2_way_line_and_cp_expected{{
        {0u, CPSize{0}}, {0u, CPSize{1}}, {0u, CPSize{2}},
        {std::numeric_limits<std::size_t>::max(), INVALID_CP_SIZE}
    }};

    static_assert(test_2_ways_cpidx_to_line_and_cp == test_2_way_line_and_cp_expected);
#  endif



    constexpr std::string_view multi_line_text = "ab\ncd\n\nef";
#  if defined(__cpp_lib_constexpr_vector)
    CONSTEXPR_FONT std::vector<Font::TextElement> ElementsForMultiLineText(const std::string& text)
    {
        std::vector<Font::TextElement> elems;
        elems.reserve(6);
        elems.emplace_back(Font::Substring(text, 0u, 2u));
        elems.emplace_back(Font::Substring(text, 2u, 3u), Font::TextElement::TextElementType::NEWLINE);
        elems.emplace_back(Font::Substring(text, 3u, 5u));
        elems.emplace_back(Font::Substring(text, 5u, 6u), Font::TextElement::TextElementType::NEWLINE);
        elems.emplace_back(Font::Substring(text, 6u, 7u), Font::TextElement::TextElementType::NEWLINE);
        elems.emplace_back(Font::Substring(text, 7u, 9u));

        SetTextElementWidths(text, elems, dummy_glyph_map, X{4}, X{8*4}, false, u8next_fn);

        return elems;
    }
#  endif

#  if defined(__cpp_lib_constexpr_vector)
    // tests line data for multi-line text
    constexpr auto test_multline_line_data = []() {
        const std::string text(multi_line_text);
        const auto elems = ElementsForMultiLineText(text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        return AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);
    };
    static_assert(test_multline_line_data().size() == 4);
    static_assert(test_multline_line_data()[0].glyph_data.size() == 2);
    static_assert(test_multline_line_data()[0].glyph_data[0].string_index == S0);
    static_assert(test_multline_line_data()[0].glyph_data[0].string_size == S1);
    static_assert(test_multline_line_data()[0].glyph_data[0].code_point_index == CP0);
    static_assert(test_multline_line_data()[0].glyph_data[0].tags.empty());
    static_assert(test_multline_line_data()[0].glyph_data[1].string_index == S1);
    static_assert(test_multline_line_data()[0].glyph_data[1].string_size == S1);
    static_assert(test_multline_line_data()[0].glyph_data[1].code_point_index == CP1);
    static_assert(test_multline_line_data()[1].glyph_data.size() == 2);
    static_assert(test_multline_line_data()[1].glyph_data[0].string_index == StrSize{3});    // newlines count for string index
    static_assert(test_multline_line_data()[1].glyph_data[0].string_size == S1);
    static_assert(test_multline_line_data()[1].glyph_data[0].code_point_index == CPSize{2}); // newlines don't count for code-point indices
    static_assert(test_multline_line_data()[1].glyph_data[0].tags.empty());
    static_assert(test_multline_line_data()[1].glyph_data[1].string_index == StrSize{4});
    static_assert(test_multline_line_data()[1].glyph_data[1].string_size == S1);
    static_assert(test_multline_line_data()[1].glyph_data[1].code_point_index == CPSize{3});
    static_assert(test_multline_line_data()[2].glyph_data.empty());
    static_assert(test_multline_line_data()[3].glyph_data.size() == 2);
    static_assert(test_multline_line_data()[3].glyph_data[0].string_index == StrSize{7});
    static_assert(test_multline_line_data()[3].glyph_data[0].string_size == S1);
    static_assert(test_multline_line_data()[3].glyph_data[0].code_point_index == CPSize{4});
    static_assert(test_multline_line_data()[3].glyph_data[0].tags.empty());
    static_assert(test_multline_line_data()[3].glyph_data[1].string_index == StrSize{8});
    static_assert(test_multline_line_data()[3].glyph_data[1].string_size == S1);
    static_assert(test_multline_line_data()[3].glyph_data[1].code_point_index == CPSize{5});


    // tests getting line and code point index in line from overall code point index text with newlines
    constexpr auto test_multiline_cpidx_to_line_and_cp = []() {
        const std::string text(multi_line_text);
        const auto elems = ElementsForMultiLineText(text);

        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);
        const auto c_to_l_and_c = [line_data](CPSize c_idx) { return LineIndexAndCPIndexFromCodePointInLines(c_idx, line_data); };

        return std::array{
            c_to_l_and_c(CPSize{0}), c_to_l_and_c(CPSize{1}),
            c_to_l_and_c(CPSize{2}), c_to_l_and_c(CPSize{3}),
            c_to_l_and_c(CPSize{4}), c_to_l_and_c(CPSize{5}),
            c_to_l_and_c(CPSize{6}), c_to_l_and_c(CPSize{7})
        };
    }();

    constexpr std::array<std::pair<std::size_t, CPSize>, 8> test_multiline_line_and_cp_expected{{
        {0u, CPSize{0}}, {0u, CPSize{1}},
        {1u, CPSize{0}}, {1u, CPSize{1}},
        {3u, CPSize{0}}, {3u, CPSize{1}},
        {std::numeric_limits<std::size_t>::max(), INVALID_CP_SIZE}, {std::numeric_limits<std::size_t>::max(), INVALID_CP_SIZE}
    }};

    static_assert(test_multiline_cpidx_to_line_and_cp == test_multiline_line_and_cp_expected);


    // tests getting overall glyph index from line and in-line glyph index in text with newlines
    constexpr auto test_multiline_lineidx_and_inline_glyph_to_overall_glyph =
        [](std::size_t line_idx, std::size_t glyph_idx)
    {
        const std::string text(multi_line_text);
        const auto elems = ElementsForMultiLineText(text);

        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        return Value(GlyphIndexInLines(line_idx, CPSize(glyph_idx), line_data));
    };

    constexpr auto gltg00 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(0, 0);
    constexpr auto gltg01 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(0, 1);
    constexpr auto gltg02 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(0, 2);
    constexpr auto gltg03 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(0, 3);
    constexpr auto gltg10 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(1, 0);
    constexpr auto gltg11 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(1, 1);
    constexpr auto gltg12 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(1, 2);
    constexpr auto gltg20 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(2, 0);
    constexpr auto gltg21 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(2, 1);
    constexpr auto gltg22 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(2, 2);
    constexpr auto gltg30 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(3, 0);
    constexpr auto gltg31 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(3, 1);
    constexpr auto gltg32 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(3, 2);
    constexpr auto gltg40 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(4, 0);
    constexpr auto gltg41 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(4, 1);
    constexpr auto gltg50 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(5, 0);
    constexpr auto gltg51 = test_multiline_lineidx_and_inline_glyph_to_overall_glyph(5, 1);

    // total glyph: 01  23    456
    // line:        00  11  2 33
    // lineglyph:   01  01    01
    //             "ab\ncd\n\nef";
    static_assert(gltg00 == 0u);
    static_assert(gltg01 == 1u);
    static_assert(gltg02 == 2u);
    static_assert(gltg03 == 2u);
    static_assert(gltg10 == 2u);
    static_assert(gltg11 == 3u);
    static_assert(gltg12 == 4u);
    static_assert(gltg20 == 4u);
    static_assert(gltg21 == 4u);
    static_assert(gltg22 == 4u);
    static_assert(gltg30 == 4u);
    static_assert(gltg31 == 5u);
    static_assert(gltg32 == 6u);
    static_assert(gltg40 == 6u);
    static_assert(gltg41 == 6u);
    static_assert(gltg50 == 6u);
    static_assert(gltg51 == 6u);
#  endif

    constexpr std::string_view tagged_test_text = "ab<i>cd</i>ef";
#  if defined(__cpp_lib_constexpr_vector)
    CONSTEXPR_FONT std::vector<Font::TextElement> ElementsForTaggedText(const std::string& text)
    {
        std::vector<Font::TextElement> elems;
        elems.reserve(5);
        elems.emplace_back(Font::Substring(text, 0u, 2u));
        elems.emplace_back(Font::Substring(text, 2u, 5u), Font::Substring(text, 3u, 4u), Font::TextElement::TextElementType::OPEN_TAG);
        elems.emplace_back(Font::Substring(text, 5u, 7u));
        elems.emplace_back(Font::Substring(text, 7u, 11u), Font::Substring(text, 9u, 10u), Font::TextElement::TextElementType::OPEN_TAG);
        elems.emplace_back(Font::Substring(text, 11u, 13u));

        SetTextElementWidths(text, elems, dummy_glyph_map, X{4}, X{8*4}, false, u8next_fn);

        return elems;
    }


    // tests getting line and code point index in line from overall code point index text with tags
    constexpr auto test_tagged_cpidx_to_line_and_cp = []() {
        const std::string text(tagged_test_text);
        const auto elems = ElementsForTaggedText(text);

        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);
        const auto c_to_l_and_c = [line_data](CPSize c_idx) { return LineIndexAndCPIndexFromCodePointInLines(c_idx, line_data); };

        return std::array{
            c_to_l_and_c(CPSize{0}), c_to_l_and_c(CPSize{1}), c_to_l_and_c(CPSize{2}), c_to_l_and_c(CPSize{3}),
            c_to_l_and_c(CPSize{4}), c_to_l_and_c(CPSize{5}), c_to_l_and_c(CPSize{6}), c_to_l_and_c(CPSize{7}),
            c_to_l_and_c(CPSize{8}), c_to_l_and_c(CPSize{9}), c_to_l_and_c(CPSize{10}), c_to_l_and_c(CPSize{11}),
            c_to_l_and_c(CPSize{12}), c_to_l_and_c(CPSize{13})
        };
    }();

    constexpr std::array<std::pair<std::size_t, CPSize>, 14> test_tagged_line_and_cp_expected{{
        {0u, CPSize{0}}, {0u, CPSize{1}}, {0u, CPSize{2}}, {0u, CPSize{3}},
        {0u, CPSize{4}}, {0u, CPSize{5}}, {0u, CPSize{6}}, {0u, CPSize{7}},
        {0u, CPSize{8}}, {0u, CPSize{9}}, {0u, CPSize{10}}, {0u, CPSize{11}},
        {0u, CPSize{12}}, {std::numeric_limits<std::size_t>::max(), INVALID_CP_SIZE}
    }};

    static_assert(test_tagged_cpidx_to_line_and_cp == test_tagged_line_and_cp_expected);


    // tests ignoring tags
    constexpr auto test_ignored_tags_cpidx_to_line_and_cp = []() {
        const std::string text(tagged_test_text);
        const auto elems = ElementsForTaggedText(text);

        const auto fmt = FORMAT_LEFT | FORMAT_TOP | FORMAT_WORDBREAK  | FORMAT_IGNORETAGS;
        const auto line_data = AssembleLineData(fmt, GG::X(888), 4u, elems, u8next_fn);
        const auto c_to_l_and_c = [line_data](CPSize c_idx) { return LineIndexAndCPIndexFromCodePointInLines(c_idx, line_data); };

        return std::array{
            c_to_l_and_c(CPSize{0}), c_to_l_and_c(CPSize{1}), c_to_l_and_c(CPSize{2}), c_to_l_and_c(CPSize{3}),
            c_to_l_and_c(CPSize{4}), c_to_l_and_c(CPSize{5}), c_to_l_and_c(CPSize{6}), c_to_l_and_c(CPSize{7}),
            c_to_l_and_c(CPSize{8}), c_to_l_and_c(CPSize{9}), c_to_l_and_c(CPSize{10}), c_to_l_and_c(CPSize{11}),
            c_to_l_and_c(CPSize{12}), c_to_l_and_c(CPSize{13})
        };
    }();

    static_assert(test_ignored_tags_cpidx_to_line_and_cp[0] == std::pair<std::size_t, CPSize>{0u, CPSize{0}});


    // tests getting code point index after previous glyph in text with newlines
    constexpr auto test_multiline_line_glyph_to_after_prev_glyph_cpi = [](std::size_t line_idx, std::size_t glyph_idx) {
        const std::string text(multi_line_text);
        const auto elems = ElementsForMultiLineText(text);

        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);
        return Value(CodePointIndexAfterPreviousGlyphInLines(line_idx, CPSize{glyph_idx}, line_data));
    };

    //  CPSize: 01  23    456
    //  line:   00  11    33
    //  glyph:  01  01    01
    //         "ab\ncd\n\nef";
    static_assert(test_multiline_line_glyph_to_after_prev_glyph_cpi(0, 0) == 0); // a
    static_assert(test_multiline_line_glyph_to_after_prev_glyph_cpi(0, 1) == 1); // b
    static_assert(test_multiline_line_glyph_to_after_prev_glyph_cpi(0, 2) == 2); // c
    static_assert(test_multiline_line_glyph_to_after_prev_glyph_cpi(0, 3) == 2); // c
    static_assert(test_multiline_line_glyph_to_after_prev_glyph_cpi(1, 0) == 2); // c
    static_assert(test_multiline_line_glyph_to_after_prev_glyph_cpi(1, 1) == 3); // d
    static_assert(test_multiline_line_glyph_to_after_prev_glyph_cpi(2, 0) == 4); // e
    static_assert(test_multiline_line_glyph_to_after_prev_glyph_cpi(3, 0) == 4); // e
    static_assert(test_multiline_line_glyph_to_after_prev_glyph_cpi(3, 1) == 5); // f
    static_assert(test_multiline_line_glyph_to_after_prev_glyph_cpi(3, 2) == 6); // null
    static_assert(test_multiline_line_glyph_to_after_prev_glyph_cpi(5, 0) == 6); // null
    static_assert(test_multiline_line_glyph_to_after_prev_glyph_cpi(5, 999) == 6); // null


    // tests getting code point index after previous glyph in text with tags
    constexpr auto test_tagged_line_glyph_to_after_prev_glyph_cpi = [](std::size_t glyph_idx) {
        const std::string text(tagged_test_text);
        const auto elems = ElementsForTaggedText(text);

        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);
        return Value(CodePointIndexAfterPreviousGlyphInLines(0u, CPSize{glyph_idx}, line_data));
    };

    //  CPSize: 01234567890123
    //  glyph:  01   23    45
    //         "ab<i>cd</i>ef";
    static_assert(test_tagged_line_glyph_to_after_prev_glyph_cpi(0) == 0); // a
    static_assert(test_tagged_line_glyph_to_after_prev_glyph_cpi(1) == 1); // b
    static_assert(test_tagged_line_glyph_to_after_prev_glyph_cpi(2) == 2); // <
    static_assert(test_tagged_line_glyph_to_after_prev_glyph_cpi(3) == 6); // d
    static_assert(test_tagged_line_glyph_to_after_prev_glyph_cpi(4) == 7); // <
    static_assert(test_tagged_line_glyph_to_after_prev_glyph_cpi(5) == 12); // f
    static_assert(test_tagged_line_glyph_to_after_prev_glyph_cpi(6) == 13); // null
#  endif
#endif
}


namespace {
    CONSTEXPR_FONT std::pair<std::size_t, CPSize> LineIndexAndCPIndexFromGlyphInLines(
        std::size_t target_glyph_index, const Font::LineVec& line_data)
    {
        // find target glyph index, return corresponding line and codepoint index
        std::size_t glyph_count = 0u;
        for (std::size_t loop_line_idx = 0; loop_line_idx < line_data.size(); ++loop_line_idx) {
            const auto& cd = line_data.at(loop_line_idx).glyph_data;
            const auto num_line_glyphs = cd.size();
            const auto target_glyph_idx_in_line = target_glyph_index - glyph_count;

            if (target_glyph_idx_in_line >= num_line_glyphs) {
                // target glyph is on a later line, if any
                glyph_count += num_line_glyphs; // skip whole line
                continue;
            }
            // glyph should be on this line
            const auto& target_glyph = cd.at(target_glyph_idx_in_line);
            const auto target_glyph_cp_idx = target_glyph.code_point_index;
            const auto& first_glyph_in_line = cd.front();
            const auto first_glyph_in_line_cp_idx = first_glyph_in_line.code_point_index;

            return {loop_line_idx, target_glyph_cp_idx - first_glyph_in_line_cp_idx};
        }
        return {std::numeric_limits<std::size_t>::max(), INVALID_CP_SIZE};
    }

#if defined(__cpp_lib_constexpr_string) && (__cpp_lib_constexpr_string >= 201907L) && defined(__cpp_lib_constexpr_vector)
    constexpr std::string_view a_space_b = "a b";

    // tests getting line and cp index for text with a space in it
    constexpr auto test_line_and_cp_idx_in_a_space_b = [](std::size_t glyph_idx) {
        const std::string text(a_space_b);
        const auto elems = TextElementForOneSubstring(text);

        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);
        return LineIndexAndCPIndexFromGlyphInLines(glyph_idx, line_data);
    };

    static_assert(test_line_and_cp_idx_in_a_space_b(0).first == 0);
    static_assert(test_line_and_cp_idx_in_a_space_b(0).second == CP0);
    static_assert(test_line_and_cp_idx_in_a_space_b(1).first == 0);
    static_assert(test_line_and_cp_idx_in_a_space_b(1).second == CP1);
    static_assert(test_line_and_cp_idx_in_a_space_b(2).first == 0);
    static_assert(test_line_and_cp_idx_in_a_space_b(2).second == CPSize{2});
    static_assert(test_line_and_cp_idx_in_a_space_b(3).first == std::numeric_limits<std::size_t>::max());
    static_assert(test_line_and_cp_idx_in_a_space_b(3).second == INVALID_CP_SIZE);



    // tests getting line and code point index in line from overall glyph index in text
    // with single code-point and combining accents. accuate_2_says_sv should contain:
    // 'a', combining accute accent, "á", sized (bytes):
    //  1               2             2
    constexpr auto test_2_ways_glyph_index_to_line_and_cpindex = [](std::size_t glyph_idx) {
        const std::string text(accute_2_ways_sv);
        const auto elems = TextElementForOneSubstring(text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);
        return LineIndexAndCPIndexFromGlyphInLines(glyph_idx, line_data);
    };

    static_assert(test_2_ways_glyph_index_to_line_and_cpindex(0).first == 0);
    static_assert(test_2_ways_glyph_index_to_line_and_cpindex(0).second == CP0);
    static_assert(test_2_ways_glyph_index_to_line_and_cpindex(1).first == 0);
    //static_assert(test_2_ways_glyph_index_to_line_and_cpindex(1).second  == CPSize{3});
    //static_assert(test_2_ways_glyph_index_to_line_and_cpindex(2).first == std::numeric_limits<std::size_t>::max());
    //static_assert(test_2_ways_glyph_index_to_line_and_cpindex(2).second == INVALID_CP_SIZE);

    constexpr auto a12 = test_2_ways_glyph_index_to_line_and_cpindex(1).second;
    constexpr auto a21 = test_2_ways_glyph_index_to_line_and_cpindex(2).first;
    constexpr auto a22 = test_2_ways_glyph_index_to_line_and_cpindex(2).second;
    static_assert(a12 == CPSize{1}); // ?? should be CPSize{3}
    static_assert(a22 == CPSize{2}); // ?? should be INVALID_CP_SIZE


    // tests getting line and code point index in line from overall glyph index in text
    // with with tags. tagged_test_text should contain: "ab<i>cd</i>ef"
    constexpr auto test_tagged_glyph_idx_to_line_and_cpindex = [](std::size_t glyph_idx) {
        const std::string text(tagged_test_text);
        const auto elems = ElementsForTaggedText(text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        return LineIndexAndCPIndexFromGlyphInLines(glyph_idx, line_data);
    };
    static_assert(test_tagged_glyph_idx_to_line_and_cpindex(0).first == 0);
    static_assert(test_tagged_glyph_idx_to_line_and_cpindex(0).second == CP0);
    static_assert(test_tagged_glyph_idx_to_line_and_cpindex(1).first == 0);
    static_assert(test_tagged_glyph_idx_to_line_and_cpindex(1).second == CP1);
    static_assert(test_tagged_glyph_idx_to_line_and_cpindex(2).second == CPSize{5});
    static_assert(test_tagged_glyph_idx_to_line_and_cpindex(3).second == CPSize{6});
    static_assert(test_tagged_glyph_idx_to_line_and_cpindex(4).second == CPSize{11});
    static_assert(test_tagged_glyph_idx_to_line_and_cpindex(5).second == CPSize{12});
    static_assert(test_tagged_glyph_idx_to_line_and_cpindex(6).second == INVALID_CP_SIZE);

#endif
}


namespace {
    CONSTEXPR_FONT std::pair<StrSize, StrSize> StringIndexAndStrSizeOfGlyphIndex(CPSize glyph_idx, const Font::LineVec& line_data)
    {
        if (line_data.empty())
            return {S0, S0}; // no glyphs, so just return default 0 position and length

        // seach through lines for the requested glyph
        CPSize glyph_count = CP0;
        for (const auto& line : line_data) {
            const auto line_sz = CPSize(line.glyph_data.size());
            if (glyph_count + line_sz <= glyph_idx) {
                // requested glyph is on a later line
                glyph_count += line_sz;
                continue;
            }
            // glyph should be on this line
            const auto glyph_offset_in_line = Value(glyph_idx - glyph_count);
            const auto& glyph = line.glyph_data.at(glyph_offset_in_line);
            return {glyph.string_index, glyph.string_size};
        }

        // glyph not found, return past end of last glyph by searching backwards from end for a line with a glyph
        for (auto line_rit = line_data.rbegin(); line_rit != line_data.rend(); ++line_rit) {
            const auto& line = *line_rit;
            if (line.Empty())
                continue;
            const auto& last_glyph = line.glyph_data.back();
            return {last_glyph.string_index + last_glyph.string_size, S0};
        }

        return {S0, S0}; // no glyphs, so just return default 0 position and length
    }


    [[maybe_unused]] CONSTEXPR_FONT std::pair<StrSize, StrSize> StringIndexAndLengthOfLineAndGlyphInLines(
        std::size_t line_idx, CPSize glyph_index, const Font::LineVec& line_data)
    {
        if (line_data.empty())
            return {S0, S0};

        // get requested line
        if (line_idx >= line_data.size()) {
            // no such line, return string index after last glyph

            // find last glyph by searching backwards from end for a line with a glyph
            for (auto line_rit = line_data.rbegin(); line_rit != line_data.rend(); ++line_rit) {
                const auto& line = *line_rit;
                if (line.Empty())
                    continue;
                const auto& last_glyph = line.glyph_data.back();
                return {last_glyph.string_index + last_glyph.string_size, S0};
            }
            return {S0, S0}; // no glyphs, so just return default 0 position and length
        }
        const auto& cd = line_data.at(line_idx).glyph_data;

        // get requested glyph
        if (Value(glyph_index) >= cd.size()) {
            // no such glyph. return string index after last glyph of this line
            return {cd.back().string_index + cd.back().string_size, S0};
        }

        // return requeste glyph position and length
        const auto& cdgi = cd.at(Value(glyph_index));
        return {cdgi.string_index, cdgi.string_size};
    }
}


std::pair<std::size_t, CPSize> GG::LineIndexAndCPIndexOfGlyph(CPSize glyph_index, const Font::LineVec& line_data)
{ return LineIndexAndCPIndexFromGlyphInLines(Value(glyph_index), line_data); }

std::pair<std::size_t, CPSize> GG::LineIndexAndCPIndexOfCodePoint(CPSize cp_index, const Font::LineVec& line_data)
{ return LineIndexAndCPIndexFromCodePointInLines(cp_index, line_data); }



namespace {
    // if line_idx is past the last line, return the string index of just past the last glyph on the last line
    //
    // if line_idx is within the valid lines and the requested code point is within the number of glyphs in that line,
    // return the string index of that glyph on that line
    //
    // if line_idx is within the valid lines but the requested glyph index is past the end of that line,
    // return the string index of just past the previous glyph, searching backwards from the end of that line
    // the returned string index may be for the last glyph on the same line, or on a previous line if there are
    // no glyphs on the requested line
    //
    // if searching back and no previous lines have a code point on them, return string index S0
    CONSTEXPR_FONT std::pair<StrSize, StrSize> StringIndexFromLineAndGlyphInLines(
        std::size_t line_idx, CPSize index, const Font::LineVec& line_data)
    {
        if (line_idx < line_data.size() && Value(index) < line_data.at(line_idx).glyph_data.size()) {
            // line is valid, and requested code point index is within the line
            const auto& cd = line_data.at(line_idx).glyph_data.at(Value(index));
            return std::pair{cd.string_index, cd.string_size};
        }

        // if there is no such line, start searching at the last (rbegin) line.
        // if there is such a line, but (due to above check) it has not enough code points, start
        // searching for the previous (rnext) code point, from the end of the requested line
        // eg. line_data.size() = 10, line_idx = 9, roffset = 10 - 1 - 9 = 0 -> line with forward idx = 9
        // eg. line_data.size() = 10, line_idx = 0, roffset = 10 - 1 - 0 = 9 -> line with forward idx = 0
        const std::size_t roffset = (line_idx >= line_data.size()) ?    // is requested line valid/present?
            0 :                                 // no -> search back from last line
            (line_data.size() - 1 - line_idx);  // yes -> search back from requested line

        for (auto rit = line_data.rbegin() + roffset; rit != line_data.rend(); ++rit) {
            if (rit->glyph_data.empty())
                continue;
            // found a line with at least one glyph on it
            const auto& cd = rit->glyph_data.back();
            return std::pair{cd.string_index + cd.string_size, S0}; // return string index to after the last glyph on the line
        }

        return std::pair(S0, S0); // no code point found, so just return index 0
    }


#if defined(__cpp_lib_constexpr_string) && (__cpp_lib_constexpr_string >= 201907L)
#  if defined(__cpp_lib_constexpr_vector)
    // tests getting string index from glyph index in text with newlines
    constexpr auto test_line_glyph_to_str_idx = []() {
        const std::string text(multi_line_text);
        const auto elems = ElementsForMultiLineText(text);

        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);
        const auto c_to_s = [line_data](std::size_t line_idx, CPSize c_idx)
        { return StringIndexFromLineAndGlyphInLines(line_idx, c_idx, line_data).first; };
        const CPSize CP2{2u}, CP3{3u};

        return std::array{
            c_to_s(0,CP0), c_to_s(0,CP1), c_to_s(0,CP2), c_to_s(0,CP3),
            c_to_s(1,CP0), c_to_s(1,CP1), c_to_s(1,CP2), c_to_s(1,CP3),
            c_to_s(2,CP0), c_to_s(2,CP1), c_to_s(2,CP2), c_to_s(2,CP3),
            c_to_s(3,CP0), c_to_s(3,CP1), c_to_s(3,CP2), c_to_s(3,CP3),
            c_to_s(4,CP0), c_to_s(4,CP1), c_to_s(4,CP2), c_to_s(4,CP3),
            c_to_s(5,CP0), c_to_s(5,CP1), c_to_s(5,CP2), c_to_s(5,CP3),
        };
    }();
    constexpr std::array<StrSize, 24> test_line_glyph_str_idx_expected{
        StrSize{0}, StrSize{1}, StrSize{2}, StrSize{2},
        StrSize{3}, StrSize{4}, StrSize{5}, StrSize{5},
        StrSize{5}, StrSize{5}, StrSize{5}, StrSize{5},
        StrSize{7}, StrSize{8}, StrSize{9}, StrSize{9},
        StrSize{9}, StrSize{9}, StrSize{9}, StrSize{9},
        StrSize{9}, StrSize{9}, StrSize{9}, StrSize{9}
    };
    static_assert(test_line_glyph_to_str_idx == test_line_glyph_str_idx_expected);


    // tests getting string index and code point string length from glyph index in text with tags
    constexpr auto test_tagged_glyph_idx_to_str_idx = [](std::size_t idx) {
        const std::string text(tagged_test_text);
        const auto elems = ElementsForTaggedText(text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        return StringIndexAndLengthOfLineAndGlyphInLines(0u, CPSize(idx), line_data);
    };

    using SzP = std::pair<std::size_t, std::size_t>;
    constexpr SzP Value(std::pair<StrSize, StrSize> szs)
    { return {Value(szs.first), Value(szs.second)}; };

    static_assert(Value(test_tagged_glyph_idx_to_str_idx(0u)) == SzP{0u, 1u});
    static_assert(Value(test_tagged_glyph_idx_to_str_idx(1u)) == SzP{1u, 1u});
    static_assert(Value(test_tagged_glyph_idx_to_str_idx(2u)) == SzP{5u, 1u});
    static_assert(Value(test_tagged_glyph_idx_to_str_idx(3u)) == SzP{6u, 1u});
    static_assert(Value(test_tagged_glyph_idx_to_str_idx(4u)) == SzP{11u, 1u});
    static_assert(Value(test_tagged_glyph_idx_to_str_idx(5u)) == SzP{12u, 1u});
    static_assert(Value(test_tagged_glyph_idx_to_str_idx(6u)) == SzP{13u, 0u});
    static_assert(Value(test_tagged_glyph_idx_to_str_idx(999u)) == SzP{13u, 0u});


    // tests getting string index and code point string length from glyph index in text with multi-byte characters
    constexpr auto test_multibyte_glyph_to_str_idx_len = [](std::size_t glyph_idx) {
        const std::string text(long_chars_sv);
        const auto elems = TextElementForOneSubstring(text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        const auto [line_idx, cp_in_line_idx] = LineIndexAndCPIndexFromGlyphInLines(glyph_idx, line_data);
        return StringIndexAndLengthOfLineAndGlyphInLines(line_idx, cp_in_line_idx, line_data);
    };

    static_assert(Value(test_multibyte_glyph_to_str_idx_len(0u)) == SzP{0u, 2u});
    static_assert(Value(test_multibyte_glyph_to_str_idx_len(1u)) == SzP{2u, 1u});
    static_assert(Value(test_multibyte_glyph_to_str_idx_len(2u)) == SzP{3u, 2u});
    static_assert(Value(test_multibyte_glyph_to_str_idx_len(3u)) == SzP{5u, 3u});
    static_assert(Value(test_multibyte_glyph_to_str_idx_len(4u)) == SzP{8u, 4u});
    static_assert(Value(test_multibyte_glyph_to_str_idx_len(5u)) == SzP{12u, 2u});
    static_assert(Value(test_multibyte_glyph_to_str_idx_len(6u)) == SzP{14u, 0u});


    // tests getting the code point from line and glyph index in text with a
    // single line with multi-byte characters. should output same index as input
    // index, up to the limit of characters in string, and one past end otherwise
    constexpr auto test_multibyte_line_glyph_to_cp = [](std::size_t line_idx, CPSize index) {
        const std::string text(long_chars_sv);
        const auto elems = TextElementForOneSubstring(text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        return CodePointIndexFromLineAndGlyphInLines(line_idx, index, line_data);
    };

    static_assert(Value(test_multibyte_line_glyph_to_cp(0u, CP0)) == 0u);
    static_assert(Value(test_multibyte_line_glyph_to_cp(0u, CP1)) == 1u);
    static_assert(Value(test_multibyte_line_glyph_to_cp(0u, CPSize{4})) == 4u);
    static_assert(Value(test_multibyte_line_glyph_to_cp(0u, CPSize{5})) == 5u);
    static_assert(Value(test_multibyte_line_glyph_to_cp(0u, CPSize{6})) == 6u);
    static_assert(Value(test_multibyte_line_glyph_to_cp(0u, CPSize{7})) == 6u);
    static_assert(Value(test_multibyte_line_glyph_to_cp(1u, CP0)) == 6u);
    static_assert(Value(test_multibyte_line_glyph_to_cp(1u, CP1)) == 6u);


    // tests getting the code point from line and glyph index in text with tags
    constexpr auto test_tagged_line_idx_to_cp = [](std::size_t line_idx, CPSize index) {
        const std::string text(tagged_test_text);
        const auto elems = ElementsForTaggedText(text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        return CodePointIndexFromLineAndGlyphInLines(line_idx, index, line_data);
    };

    static_assert(Value(test_tagged_line_idx_to_cp(0u, CP0)) == 0u);
    static_assert(Value(test_tagged_line_idx_to_cp(0u, CP1)) == 1u);
    static_assert(Value(test_tagged_line_idx_to_cp(0u, CPSize{2})) == 5u);
    static_assert(Value(test_tagged_line_idx_to_cp(0u, CPSize{3})) == 6u);
    static_assert(Value(test_tagged_line_idx_to_cp(0u, CPSize{4})) == 11u);
    static_assert(Value(test_tagged_line_idx_to_cp(0u, CPSize{5})) == 12u);
    static_assert(Value(test_tagged_line_idx_to_cp(0u, CPSize{6})) == 13u);
    static_assert(Value(test_tagged_line_idx_to_cp(0u, CPSize{7})) == 13u);
    static_assert(Value(test_tagged_line_idx_to_cp(1u, CP0)) == 13u);
    static_assert(Value(test_tagged_line_idx_to_cp(2u, CP1)) == 13u);


    // tests getting the code point from line and glyph index in text with newlines
    constexpr auto test_multiline_line_glyph_to_cp = [](std::size_t line_idx, CPSize index) {
        const std::string text(multi_line_text);
        const auto elems = ElementsForMultiLineText(text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        return CodePointIndexFromLineAndGlyphInLines(line_idx, index, line_data);
    };

    static_assert(Value(test_multiline_line_glyph_to_cp(0u, CP0)) == 0u);
    static_assert(Value(test_multiline_line_glyph_to_cp(0u, CP1)) == 1u);
    static_assert(Value(test_multiline_line_glyph_to_cp(0u, CPSize{2})) == 2u);
    static_assert(Value(test_multiline_line_glyph_to_cp(0u, CPSize{3})) == 2u);
    static_assert(Value(test_multiline_line_glyph_to_cp(1u, CP0)) == 2u);
    static_assert(Value(test_multiline_line_glyph_to_cp(1u, CP1)) == 3u);
    static_assert(Value(test_multiline_line_glyph_to_cp(1u, CPSize{2})) == 4u);
    static_assert(Value(test_multiline_line_glyph_to_cp(1u, CPSize{3})) == 4u);
    static_assert(Value(test_multiline_line_glyph_to_cp(2u, CP0)) == 4u);
    static_assert(Value(test_multiline_line_glyph_to_cp(2u, CP1)) == 4u);
    static_assert(Value(test_multiline_line_glyph_to_cp(3u, CP0)) == 4u);
    static_assert(Value(test_multiline_line_glyph_to_cp(3u, CP1)) == 5u);
    static_assert(Value(test_multiline_line_glyph_to_cp(3u, CPSize{2})) == 6u);
    static_assert(Value(test_multiline_line_glyph_to_cp(4u, CP1)) == 6u);
    static_assert(Value(test_multiline_line_glyph_to_cp(4u, CP1)) == 6u);
    static_assert(Value(test_multiline_line_glyph_to_cp(5u, CPSize{2})) == 6u);
    static_assert(Value(test_multiline_line_glyph_to_cp(6u, CPSize{3})) == 6u);
#  endif
#endif
}

namespace {
    CONSTEXPR_FONT CPSize OnePastLastGlyphIdx(const Font::LineVec& line_data)
    {
        // index of one past last glyph in line data: search backwards from last line for a glyph
        for (auto rit = line_data.rbegin(); rit != line_data.rend(); ++rit) {
            const auto& cd = rit->glyph_data;
            if (!cd.empty())
                return CPSize(cd.size()) + CP1;
        }
        return CP0; // no glyphs in text?
    }


    CONSTEXPR_FONT std::pair<StrSize, StrSize> GlyphIndicesRangeToStringSizeIndicesInLines(
        CPSize start_idx, CPSize end_idx, const Font::LineVec& line_data)
    {
        if (start_idx == INVALID_CP_SIZE || end_idx == INVALID_CP_SIZE)
            return {S0, S0};
        CPSize checked_start_glyph_idx = std::max(CP0, std::min(start_idx, end_idx));

        // index of one past last glyph
        CPSize end_glyph_idx = OnePastLastGlyphIdx(line_data);
        CPSize clamped_end_idx = std::min(end_glyph_idx, std::max(start_idx, end_idx));

        // get string index of first glyph
        const auto start_str_idx = StringIndexAndStrSizeOfGlyphIndex(checked_start_glyph_idx, line_data).first;
        if (checked_start_glyph_idx == clamped_end_idx || clamped_end_idx == CP0)
            return {start_str_idx, start_str_idx};

        // get string index of glyph prior to end index
        const auto [last_str_idx, last_str_size] = StringIndexAndStrSizeOfGlyphIndex(clamped_end_idx - CP1, line_data);


        // string index of start code point and just after final code point...
        return {start_str_idx, last_str_idx + last_str_size};
    }

#if defined(__cpp_lib_constexpr_string) && (__cpp_lib_constexpr_string >= 201907L)
#  if defined(__cpp_lib_constexpr_vector)
    // tests getting a range pair of string indices from a range pair of glyph indices into text with tags,
    // where the second value should be just after the previous character in the text, which is not the same as
    // before the second character, since there could be non-rendered tag-text code points between them
    constexpr auto test_tagged_glyph_to_str_idx_range = [](std::size_t low_idx, std::size_t high_idx) {
        const std::string text(tagged_test_text);
        const auto elems = ElementsForTaggedText(text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        return GlyphIndicesRangeToStringSizeIndicesInLines(CPSize{low_idx}, CPSize{high_idx}, line_data);
    };

    static_assert(test_tagged_glyph_to_str_idx_range(0u, 999u) == std::pair(StrSize{0u}, StrSize{13u}));
    static_assert(test_tagged_glyph_to_str_idx_range(1u, 2u) == std::pair(StrSize{1u}, StrSize{2u}));
    static_assert(test_tagged_glyph_to_str_idx_range(0u, 4u) == std::pair(StrSize{0u}, StrSize{7u}));
    static_assert(test_tagged_glyph_to_str_idx_range(2u, 4u) == std::pair(StrSize{5u}, StrSize{7u}));


    constexpr auto to_chars = [](std::pair<StrSize, StrSize> idx) -> std::pair<char, char>
    { return {tagged_test_text[Value(idx.first)], tagged_test_text[Value(idx.second)]}; };

#    if defined(_MSC_VER)
    static_assert(to_chars(test_tagged_glyph_to_str_idx_range(0u, 999u)) == std::pair('a', 0));
#    endif
    static_assert(to_chars(test_tagged_glyph_to_str_idx_range(1u, 2u)) == std::pair('b', '<'));
    static_assert(to_chars(test_tagged_glyph_to_str_idx_range(0u, 4u)) == std::pair('a', '<'));
    static_assert(to_chars(test_tagged_glyph_to_str_idx_range(2u, 4u)) == std::pair('c', '<'));


    constexpr auto to_sv = [](std::pair<StrSize, StrSize> idx) -> std::string_view
    { return tagged_test_text.substr(Value(idx.first), Value(idx.second-idx.first)); };

    static_assert(to_sv(test_tagged_glyph_to_str_idx_range(0u, 999u)) == tagged_test_text);
    static_assert(to_sv(test_tagged_glyph_to_str_idx_range(0u, 6u)) == tagged_test_text);
    static_assert(to_sv(test_tagged_glyph_to_str_idx_range(0u, 5u)) == "ab<i>cd</i>e");
    static_assert(to_sv(test_tagged_glyph_to_str_idx_range(0u, 4u)) == "ab<i>cd");
    static_assert(to_sv(test_tagged_glyph_to_str_idx_range(0u, 3u)) == "ab<i>c");
    static_assert(to_sv(test_tagged_glyph_to_str_idx_range(1u, 2u)) == "b");
    static_assert(to_sv(test_tagged_glyph_to_str_idx_range(1u, 3u)) == "b<i>c");
    static_assert(to_sv(test_tagged_glyph_to_str_idx_range(1u, 5u)) == "b<i>cd</i>e");
    static_assert(to_sv(test_tagged_glyph_to_str_idx_range(2u, 4u)) == "cd");
    static_assert(to_sv(test_tagged_glyph_to_str_idx_range(2u, 5u)) == "cd</i>e");
#  endif
#endif
}


std::pair<StrSize, StrSize> GG::GlyphIndicesRangeToStringSizeIndices(
    CPSize start_idx, CPSize end_idx, const Font::LineVec& line_data)
{ return GlyphIndicesRangeToStringSizeIndicesInLines(start_idx, end_idx, line_data); }


namespace {
    CONSTEXPR_FONT StrSize CodePointIndexToStringSizeIndexInLines(
        CPSize cp_idx, const Font::LineVec& line_data) noexcept
    {
        static_assert(noexcept(line_data.begin()->Empty()));
        // LineData contain info about glyphs, not code points, so can't directly access
        // the underlying code points in the text. Instead, can check the code point indices
        // of the glyphs to find the requested ones.
        for (const auto& line : line_data) {
            if (line.Empty())
                continue;
            const auto& glyph_data = line.glyph_data;
            if (glyph_data.front().code_point_index > cp_idx)
                break; // no such code point in glyphs
            if (glyph_data.back().code_point_index < cp_idx)
                continue; // is not yet on this line
            // does a glyph in this line have the requested code point index?
            for (const auto& glyph : glyph_data) {
                if (glyph.code_point_index == cp_idx)
                    return glyph.string_index;
            }
        }
        return INVALID_S_SIZE; // didn't find glyph with requested code point index
    }


    CONSTEXPR_FONT std::pair<StrSize, StrSize> CodePointIndicesRangeToStringSizeIndicesInLines(
        CPSize start_idx, CPSize end_idx, const Font::LineVec& line_data) noexcept
    {
        static_assert(noexcept(CodePointIndexToStringSizeIndexInLines(start_idx, line_data)));
        return {CodePointIndexToStringSizeIndexInLines(start_idx, line_data),
                CodePointIndexToStringSizeIndexInLines(end_idx, line_data)};
    }

}

std::pair<StrSize, StrSize> GG::CodePointIndicesRangeToStringSizeIndices(
    CPSize start_idx, CPSize end_idx, const Font::LineVec& line_data) noexcept
{
    static_assert(noexcept(CodePointIndicesRangeToStringSizeIndicesInLines(start_idx, end_idx, line_data)));
    return CodePointIndicesRangeToStringSizeIndicesInLines(start_idx, end_idx, line_data);
}


namespace {
    // These are the types found by the regular expression: XML open/close tags, text and
    // whitespace.  Each type will correspond to a type of TextElement.
    constexpr std::size_t full_regex_tag_idx = 0;
    constexpr std::size_t tag_name_tag_idx = 1;
    constexpr std::size_t open_bracket_tag_idx = 2;
    constexpr std::size_t close_bracket_tag_idx = 3;
    constexpr std::size_t whitespace_tag_idx = 4;
    constexpr std::size_t text_tag_idx = 5;


    /** TagHandler stores a set of all known tags and provides pre-compiled regexs for those tags.

    Known tags are tags that will be parsed into TextElement OPEN_TAG or CLOSE_TAG. */
    class TagHandler {
    public:
        /** Add a tag to the set of known tags.*/
        void Insert(std::vector<std::string_view> tags)
        {
            std::unique_lock lock{m_mutex};
            std::copy_if(tags.begin(), tags.end(), std::back_inserter(m_custom_tags),
                         [this](const auto tag) { return !IsKnownImpl<false>(tag); });
        }

        bool IsKnown(std::string_view tag) const
        { return IsKnownImpl<true>(tag); }

    private:
        template <bool require_lock>
        bool IsKnownImpl(std::string_view tag) const
        {
            const auto matches_tag = [tag](const auto sv) noexcept{ return sv == tag; };
            if (std::any_of(m_default_tags.begin(), m_default_tags.end(), matches_tag)) {
                return true;
            } else if constexpr (require_lock) {
                std::shared_lock lock{m_mutex};
                return std::any_of(m_custom_tags.begin(), m_custom_tags.end(), matches_tag);
            } else {
                return std::any_of(m_custom_tags.begin(), m_custom_tags.end(), matches_tag);
            }
        }

        // set of tags known to the handler
        static constexpr std::array<std::string_view, 10> m_default_tags{
            {Font::ITALIC_TAG, Font::SHADOW_TAG, Font::UNDERLINE_TAG, Font::SUPERSCRIPT_TAG,
             Font::SUBSCRIPT_TAG, Font::RGBA_TAG, Font::ALIGN_LEFT_TAG, Font::ALIGN_CENTER_TAG,
             Font::ALIGN_RIGHT_TAG, Font::RESET_TAG}};

        std::vector<std::string_view> m_custom_tags;
        mutable std::shared_mutex m_mutex;
    } tag_handler;

    bool MatchesKnownTagStr(std::string_view str)
    { return tag_handler.IsKnown(str); }

    bool MatchesKnownTag(const boost::xpressive::ssub_match& sm)
    { return MatchesKnownTagStr(sm.str()); }


    namespace xpr = boost::xpressive;

    // Synonyms for s1 thru s5 sub matches
    const xpr::mark_tag tag_name_tag{tag_name_tag_idx};
    const xpr::mark_tag open_bracket_tag{open_bracket_tag_idx};
    const xpr::mark_tag close_bracket_tag(close_bracket_tag_idx);
    const xpr::mark_tag whitespace_tag(whitespace_tag_idx);
    const xpr::mark_tag text_tag(text_tag_idx);

    // The comments before each regex are intended to clarify the mapping from xpressive
    // notation to the more typical regex notation.  If you read xpressive or don't read
    // regex then ignore them.

    // -+ 'non-greedy',   ~ 'not',   set[|] 'set',    _s 'space' = 'anything but space or <'
    const xpr::sregex TAG_PARAM = -+~xpr::set[xpr::_s | '<'];

    // *blank  'zero or more greedy whitespace',   >> 'followed by',    _ln 'newline',
    // (set = 'a', 'b') is '[ab]',    +blank 'one or more greedy blank'
    const xpr::sregex WHITESPACE = (*xpr::blank >> (xpr::_ln | (xpr::set = '\n', '\r', '\f'))) | +xpr::blank;

    // < followed by not space or <   or one or more not space or <
    const xpr::sregex TEXT = ('<' >> *~xpr::set[xpr::_s | '<']) | (+~xpr::set[xpr::_s | '<']);

    const xpr::sregex WHITESPACE_OR_TEXT = (whitespace_tag = WHITESPACE) | (text_tag = TEXT);

    // +_w one or more greedy word chars,  () group no capture,  [] semantic operation
    const xpr::sregex TAG_NAME = (+xpr::_w)[xpr::check(&MatchesKnownTag)];

    const xpr::sregex TAGGED_TEXT_PARSER =
            ('<' >> (tag_name_tag = TAG_NAME)
                 >> xpr::repeat<0, 9>(+xpr::blank >> TAG_PARAM)
                 >> (open_bracket_tag.proto_base() = '>'))

         |  ("</" >> (tag_name_tag = TAG_NAME)
                  >> (close_bracket_tag.proto_base() = '>'))

         |  (whitespace_tag = WHITESPACE) | (text_tag = TEXT);
}


///////////////////////////////////////
// class GG::Font::TextElement
///////////////////////////////////////
#if defined(__cpp_lib_constexpr_string) && (__cpp_lib_constexpr_string >= 201907L)
namespace {
    constexpr std::string_view TEST_TEXT_WITH_TAGS = "default<i>ital<u>_ul_it_</i>   _just_ul_</u>\nsecond line<i><sup>is";

    static_assert([]() {
        const std::string text{TEST_TEXT_WITH_TAGS};
        return Font::Substring(text, 7u, 10u) == "<i>" &&
               Font::Substring(text, 8u, 9u) == "i";
    }());

#  if defined(__cpp_lib_constexpr_vector)

    static_assert([]() {
        const std::string text(TEST_TEXT_WITH_TAGS);
        Font::TextTag tt{Font::TextElement::TextElementType::OPEN_TAG, Font::Substring(text, 8u, 9u), 3u};
        return tt.IsOpenTag() && tt.tag_name == "i";
     }());

    static_assert([]() {
        const std::string text(TEST_TEXT_WITH_TAGS);
        Font::TextElement te_open{Font::Substring(text, 7u, 10u), Font::Substring(text, 8u, 9u),
                                  Font::TextElement::TextElementType::OPEN_TAG};
        return te_open.IsOpenTag() && te_open.text == "<i>" && te_open.tag_name == "i" &&
               te_open.text.offsets() == std::pair(7u, 10u);
     }());

    constexpr auto TestTextElems(const std::string& text)
    {
        using TET = Font::TextElement::TextElementType;
        using Substring = Font::Substring;
        std::vector<Font::TextElement> text_elems;
        text_elems.emplace_back(Substring(text, 0u, 7u));
        text_elems.emplace_back(Substring(text, 7u, 10u), Substring(text, 8u, 9u), TET::OPEN_TAG);
        text_elems.emplace_back(Substring(text, 10u, 14u));
        text_elems.emplace_back(Substring(text, 14u, 17u), Substring(text, 15u, 16u), TET::OPEN_TAG);
        text_elems.emplace_back(Substring(text, 17u, 24u));
        text_elems.emplace_back(Substring(text, 24u, 28u), Substring(text, 26u, 27u), TET::CLOSE_TAG);
        text_elems.emplace_back(Substring(text, 28u, 31u), TET::WHITESPACE);
        text_elems.emplace_back(Substring(text, 31u, 40u));
        text_elems.emplace_back(Substring(text, 40u, 44u), Substring(text, 42u, 43u), TET::CLOSE_TAG);
        text_elems.emplace_back(Substring(text, 44u, 45u), TET::NEWLINE);
        text_elems.emplace_back(Substring(text, 45u, 51u));
        text_elems.emplace_back(Substring(text, 51u, 52u), TET::WHITESPACE);
        text_elems.emplace_back(Substring(text, 52u, 56u));
        text_elems.emplace_back(Substring(text, 56u, 59u), Substring(text, 57u, 58u), TET::OPEN_TAG);
        text_elems.emplace_back(Substring(text, 59u, 64u), Substring(text, 60u, 63u), TET::OPEN_TAG);
        text_elems.emplace_back(Substring(text, 64u, 66u));

        SetTextElementWidths(text, text_elems, dummy_glyph_map, X{4}, X{8*4}, false, u8next_fn);

        return text_elems;
    }

    static_assert([]() {
        const std::string test_text(TEST_TEXT_WITH_TAGS);
        const auto text_elems = TestTextElems(test_text);

        return text_elems.size() == 16 &&
            text_elems[0].text == "default" &&
            text_elems[1].IsOpenTag() && text_elems[1].tag_name == "i" && Value(text_elems[1].StringSize()) == 3 &&
            text_elems[2].text == "ital" &&
            text_elems[3].IsOpenTag() && text_elems[3].tag_name == "u" && Value(text_elems[3].StringSize()) == 3 &&
            text_elems[4].text == "_ul_it_" &&
            text_elems[5].IsCloseTag() && text_elems[5].tag_name == "i" && Value(text_elems[5].StringSize()) == 4 &&
            text_elems[6].IsWhiteSpace() && text_elems[6].text == "   " &&
            text_elems[7].text == "_just_ul_" &&
            text_elems[8].IsCloseTag() && text_elems[8].tag_name == "u" && Value(text_elems[8].StringSize()) == 4 &&
            text_elems[9].IsNewline() && text_elems[9].text == "\n" &&
            text_elems[10].text == "second" &&
            text_elems[11].IsWhiteSpace() &&
            text_elems[12].text == "line" &&
            text_elems[13].IsOpenTag() &&
            text_elems[14].IsOpenTag() &&
            text_elems[15].text == "is";
    }());

    constexpr auto element_widths = []() {
        const std::string test_text(TEST_TEXT_WITH_TAGS);
        const auto text_elems = TestTextElems(test_text);

        std::array<int32_t, 16> widths{0};
        for (std::size_t idx = 0; idx < std::min(widths.size(), text_elems.size()); ++idx)
            widths[idx] = Value(sum(text_elems[idx].widths));
        return widths;
    }();

    constexpr decltype(element_widths) element_widths_expected{{28,12,16,12,28,16,12,36,
                                                                16, 0,24, 4,16,12,20, 8}};
    namespace{
        static_assert(element_widths.size() == element_widths_expected.size());
        static_assert(element_widths[0] == element_widths_expected[0]);
        static_assert(element_widths[1] == element_widths_expected[1]);
        static_assert(element_widths[2] == element_widths_expected[2]);
        static_assert(element_widths[3] == element_widths_expected[3]);
        static_assert(element_widths[4] == element_widths_expected[4]);
        static_assert(element_widths[5] == element_widths_expected[5]);
        static_assert(element_widths[6] == element_widths_expected[6]);
        static_assert(element_widths[7] == element_widths_expected[7]);
        static_assert(element_widths[8] == element_widths_expected[8]);
        static_assert(element_widths[9] == element_widths_expected[9]);
        static_assert(element_widths[10] == element_widths_expected[10]);
        static_assert(element_widths[11] == element_widths_expected[11]);
        static_assert(element_widths[12] == element_widths_expected[12]);
        static_assert(element_widths[13] == element_widths_expected[13]);
        static_assert(element_widths[14] == element_widths_expected[14]);
        static_assert(element_widths[15] == element_widths_expected[15]);
    }
#  endif
}
#endif

namespace {
    CONSTEXPR_FONT GG::Pt GetExtent(const auto& line_data, Y lineskip, Y height) {
        X x = X0;
        for (const auto& line : line_data)
            x = std::max(x, line.Width());

        const auto ld_size = static_cast<int>(line_data.size());
        const bool is_empty = line_data.empty() || (ld_size == 1 && line_data.front().Empty());
        Y y = is_empty ? Y0 : ((ld_size - 1) * lineskip + height);
        return {x, y};
    };

#if defined(__cpp_lib_constexpr_string) && (__cpp_lib_constexpr_string >= 201907L) && defined(__cpp_lib_constexpr_vector)
    constexpr auto test_getting_extent = []() {
        const auto extent =
            GetExtent(AssembleLineData(FORMAT_LEFT | FORMAT_TOP, GG::X(99999), 4u,
                                       TestTextElems(std::string{TEST_TEXT_WITH_TAGS}), u8next_fn),
                      Y{8}, Y{8});
        return extent;
    };

    constexpr auto test_extent_x = Value(test_getting_extent().x);
    constexpr auto test_extent_y = Value(test_getting_extent().y);
    static_assert(test_extent_x == 120);
    static_assert(test_extent_y == 16);
#endif
}

namespace {
    CONSTEXPR_FONT std::pair<CPSize, CPSize> GlyphAndCPIndicesOfXInLine(const Font::LineData::GlyphDataVec& glyph_data, X x)
    {
        if (glyph_data.empty())
            return {CP0, CP0};
        const CPSize cd_size_cp{glyph_data.size()}; // must be >= CP1

        CPSize glyph_idx = CP0;
        for (; glyph_idx < cd_size_cp; ++glyph_idx) {
            const X curr_extent = glyph_data.at(Value(glyph_idx)).extent;

            if (x <= curr_extent) {
                // the point falls within the character at index retval
                const X prev_extent = (glyph_idx > CP0) ? glyph_data.at(Value(glyph_idx - CP1)).extent : X0;

                // if the point is more than halfway across the character, put the cursor *after* the character
                if ((prev_extent + curr_extent) <= x*2)
                    ++glyph_idx;
                break;
            }
        }

        glyph_idx = std::min(glyph_idx, cd_size_cp); // range check for safety

        CPSize cp_idx = CP0;
        if (glyph_idx == CP0) {
            cp_idx = CP0;
        } else if (glyph_idx < cd_size_cp) {
            cp_idx = glyph_data.at(Value(glyph_idx)).code_point_index;
        } else {
            const auto& last_glyph_data = glyph_data.at(Value(glyph_idx - CP1));
            cp_idx = last_glyph_data.code_point_index + CP1; // one code point past last glyph
        }
        return {glyph_idx, cp_idx};
    }

#if defined(__cpp_lib_constexpr_string) && (__cpp_lib_constexpr_string >= 201907L)
#  if defined(__cpp_lib_constexpr_vector)

    constexpr auto x_glyph_cp = []() {            //  01234567890123    // code points
        const std::string text(tagged_test_text); // "ab<i>cd</i>ef"    // raw text
                                                  //  01   23    45     // glyphs
        const auto elems = ElementsForTaggedText(text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);
        const auto& cd0 = line_data.front().glyph_data;

        const auto get_gly_cp = [&cd0](uint8_t x) {
            const auto temp = GlyphAndCPIndicesOfXInLine(cd0, X{x});
            return std::pair{static_cast<uint8_t>(temp.first), static_cast<uint8_t>(temp.second)};
        };

        std::array<uint8_t, 32> retval1{};
        std::array<uint8_t, 32> retval2{};
        for (uint8_t x_idx = 0u; x_idx < retval1.size(); ++x_idx)
            std::tie(retval1[x_idx], retval2[x_idx]) = get_gly_cp(x_idx);

        return std::pair{retval1, retval2};
    }();

    constexpr std::array<uint8_t, 32> glyphs_of_x_expected{0,0, 1,1,1,1, 2,2,2,2, 3,3,3,3, 4,4,4,4,
                                                                5,5,5,5, 6,6,6,6, 6,6,6,6, 6,6};
    static_assert(x_glyph_cp.first == glyphs_of_x_expected);

    constexpr std::array<uint8_t, 32> cps_of_x_expected{0,0, 1,1,1,1, 5,5,5,5, 6,6,6,6, 11,11,11,11,
                                                             12,12,12,12, 13,13,13,13, 13,13,13,13, 13,13};
    static_assert(x_glyph_cp.second == cps_of_x_expected);

#  endif
#endif
}

CPSize GG::GlyphIndexOfX(const Font::LineData::GlyphDataVec& glyph_data, X x, X offset)
{ return GlyphAndCPIndicesOfXInLine(glyph_data, x + offset).first; }

CPSize GG::GlyphIndexOfXOnLine0(const Font::LineVec& line_data, X x, X offset)
{ return line_data.empty() ? CP0 : GlyphAndCPIndicesOfXInLine(line_data.front().glyph_data, x + offset).first; }

CPSize GG::CodePointIndexOfX(const Font::LineData::GlyphDataVec& glyph_data, X x, X offset)
{ return GlyphAndCPIndicesOfXInLine(glyph_data, x + offset).second; }

CPSize GG::CodePointIndexOfXOnLine0(const Font::LineVec& line_data, X x, X offset)
{ return line_data.empty() ? CP0 : GlyphAndCPIndicesOfXInLine(line_data.front().glyph_data, x + offset).second; }


///////////////////////////////////////
// class GG::Font::TextAndElementsAssembler
///////////////////////////////////////
GG::Font::TextAndElementsAssembler::TextAndElementsAssembler(const Font& font) :
    m_font(font)
{}

GG::Font::TextAndElementsAssembler::TextAndElementsAssembler(const Font& font, std::size_t text_capacity,
                                                             std::size_t elements_capacity) :
    m_font(font)
{
    m_text.reserve(text_capacity);
    m_text_elements.reserve(elements_capacity);
}

std::pair<std::string, std::vector<GG::Font::TextElement>>
GG::Font::TextAndElementsAssembler::Extract()
{
    SetTextElementWidths(m_text, m_text_elements, m_font.GetGlyphs(), m_font.SpaceWidth(),
                         m_font.SpaceWidth() * 8, false);
    return std::pair(std::move(m_text), std::move(m_text_elements));
}

GG::Font::TextAndElementsAssembler& GG::Font::TextAndElementsAssembler::AddOpenTag(std::string_view tag)
{
    if (!MatchesKnownTagStr(tag))
        return *this;

    // Create open tag like "<tag>" with no parameters
    const auto tag_begin = m_text.size();
    const auto tag_name_begin = m_text.append("<").size();
    const auto tag_name_end = m_text.append(tag).size();
    const auto tag_end = m_text.append(">").size();

    Substring text{m_text, tag_begin, tag_end};
    Substring tag_name{m_text, tag_name_begin, tag_name_end};
    m_text_elements.emplace_back(text, tag_name, Font::TextElement::TextElementType::OPEN_TAG);

    return *this;
}

GG::Font::TextAndElementsAssembler& GG::Font::TextAndElementsAssembler::AddOpenTag(
    std::string_view tag, const std::vector<std::string>& params)
{
    if (!MatchesKnownTagStr(tag))
        return *this;

    const auto tag_begin = m_text.size();

    // Create the opening part of an open tag, like "<tag"
    const auto tag_name_begin = m_text.append("<").size();
    const auto tag_name_end = m_text.append(tag).size();
    Substring tag_name{m_text, tag_name_begin, tag_name_end};

    std::vector<Substring> pass_params;
    pass_params.reserve(params.size());
    // add params, like: "... param1 param2 ..."
    for (const auto& param : params) {
        m_text.append(" ");
        const auto param_begin = m_text.size();
        const auto param_end = m_text.append(param).size();
        pass_params.emplace_back(m_text, param_begin, param_end);
    }

    // Create the close part of an open tag to complete the tag, like ">"
    auto tag_end = m_text.append(">").size();
    Substring text{m_text, tag_begin, tag_end};

    m_text_elements.emplace_back(text, tag_name, std::move(pass_params), TextElement::TextElementType::OPEN_TAG);

    return *this;
}

GG::Font::TextAndElementsAssembler& GG::Font::TextAndElementsAssembler::AddCloseTag(std::string_view tag)
{
    if (!MatchesKnownTagStr(tag))
        return *this;

    // Create a close tag that looks like "</tag>"
    const auto tag_begin = m_text.size();
    const auto tag_name_begin = m_text.append("</").size();
    const auto tag_name_end = m_text.append(tag).size();
    const auto tag_end = m_text.append(">").size();

    Substring text{m_text, tag_begin, tag_end};
    Substring tag_name{m_text, tag_name_begin, tag_name_end};
    m_text_elements.emplace_back(text, tag_name, TextElement::TextElementType::CLOSE_TAG);

    return *this;
}

GG::Font::TextAndElementsAssembler& GG::Font::TextAndElementsAssembler::AddText(std::string_view text)
{
    const auto begin = m_text.size();
    const auto end = m_text.append(text).size();
    m_text_elements.emplace_back(Substring{m_text, begin, end});
    return *this;
}

GG::Font::TextAndElementsAssembler& GG::Font::TextAndElementsAssembler::AddWhitespace(std::string_view whitespace)
{
    auto begin = m_text.size();
    auto end = m_text.append(whitespace).size();
    m_text_elements.emplace_back(Substring(m_text, begin, end),
                                 Font::TextElement::TextElementType::WHITESPACE);
    return *this;
}

GG::Font::TextAndElementsAssembler& GG::Font::TextAndElementsAssembler::AddNewline()
{
    m_text_elements.emplace_back(Font::TextElement::TextElementType::NEWLINE);
    return *this;
}

GG::Font::TextAndElementsAssembler& GG::Font::TextAndElementsAssembler::AddOpenTag(Clr color)
{
    std::vector<std::string> params = { std::to_string(color.r),
                                        std::to_string(color.g),
                                        std::to_string(color.b),
                                        std::to_string(color.a) };
    AddOpenTag("rgba", params);
    return *this;
}

///////////////////////////////////////
// class GG::Font
///////////////////////////////////////
namespace {
#if defined(__cpp_constinit)
    constinit
#endif
    Font::RenderCache shared_cache{};
}



namespace {
    template <typename RenderCacheType>
    constexpr void StoreGlyphImpl(RenderCacheType& cache, Clr color, Pt pt,
                                  const Font::Glyph& glyph, int x_top_offset, int y_shift)
    {
        const auto& tc = glyph.tex_coords;
        const auto lb = static_cast<GLfloat>(pt.x + glyph.left_bearing);
        const auto w = static_cast<GLfloat>(glyph.width);
        const auto t = static_cast<GLfloat>(pt.y + glyph.y_offset);

        cache.coordinates.store(std::array{tc[0], tc[1], tc[2], tc[1], tc[2], tc[3], tc[0], tc[3]});

        cache.vertices.store(std::array{lb + x_top_offset,     t + y_shift,
                             lb + w + x_top_offset, t + y_shift,
                             lb + w - x_top_offset, t + glyph.height + y_shift,
                             lb - x_top_offset,     t + glyph.height + y_shift});

        cache.colors.template store<4>(color);
    }

    struct [[nodiscard]] GlyphOffsets {
        constexpr GlyphOffsets() noexcept = default;
        constexpr GlyphOffsets(int i, int s, int ss) noexcept :
            italics_offset(i), shadow_offset(s), super_sub_offset(ss)
        {}
        constexpr GlyphOffsets(double i, double s, double ss) noexcept :
            GlyphOffsets(static_cast<int>(i), static_cast<int>(s), static_cast<int>(ss))
        {}

        int italics_offset = 0;
        int shadow_offset = 0;
        int super_sub_offset = 0;
    };
    struct [[nodiscard]] GlyphSizesDescent {
        Y descent = Y0;
        Y height = Y0;
        Y underline_height = Y0;
        Y underline_offset = Y0;
    };

    template <typename RenderCacheType>
    constexpr void StoreUnderlineImpl(RenderCacheType& cache, Clr color, Pt pt, X advance,
                                      GlyphSizesDescent gsd)
    {
        X x1 = pt.x;
        Y y1(pt.y + gsd.height + gsd.descent - gsd.underline_offset);
        X x2 = x1 + advance;
        Y y2(y1 + gsd.underline_height);

        cache.underline_vertices.store(x1, y1);
        cache.underline_colors.store(color);
        cache.underline_vertices.store(x2, y1);
        cache.underline_colors.store(color);
        cache.underline_vertices.store(x2, y2);
        cache.underline_colors.store(color);
        cache.underline_vertices.store(x1, y2);
        cache.underline_colors.store(color);
    }

    template <typename RenderCacheType>
    constexpr void StoreGlyph(Pt pt, const Font::Glyph& glyph,
                              GlyphOffsets go, GlyphSizesDescent gsd,
                              const Font::RenderState& render_state, RenderCacheType& cache)
    {
        const int italic_offset = render_state.UseItalics() ? go.italics_offset : 0;
        const int shadow_offset = render_state.UseShadow() ? go.shadow_offset : 0;
        const int super_sub_offset = -render_state.SuperSubShift() * go.super_sub_offset;

        // render shadows?
        if (shadow_offset > 0) {
            StoreGlyphImpl(cache, CLR_BLACK, pt + Pt(X1, Y0), glyph, italic_offset, super_sub_offset);
            StoreGlyphImpl(cache, CLR_BLACK, pt + Pt(X0, Y1), glyph, italic_offset, super_sub_offset);
            StoreGlyphImpl(cache, CLR_BLACK, pt + Pt(-X1, Y0), glyph, italic_offset, super_sub_offset);
            StoreGlyphImpl(cache, CLR_BLACK, pt + Pt(X0, -Y1), glyph, italic_offset, super_sub_offset);
            if (render_state.DrawUnderline()) {
                StoreUnderlineImpl(cache, CLR_BLACK, pt + Pt(X0, Y1), X{glyph.advance}, gsd);
                StoreUnderlineImpl(cache, CLR_BLACK, pt + Pt(X0, -Y1), X{glyph.advance}, gsd);
            }
        }

        // render main text
        StoreGlyphImpl(cache, render_state.CurrentColor(), pt, glyph, italic_offset, super_sub_offset);
        if (render_state.DrawUnderline())
            StoreUnderlineImpl(cache, render_state.CurrentColor(), pt, X{glyph.advance}, gsd);
    }


#if defined(__cpp_lib_constexpr_vector) && defined(__cpp_lib_constexpr_string)
    struct CxRenderCache {
        struct CxBufferFloat2
        {
            std::vector<float>           b_data;
            static constexpr std::size_t b_elements_per_item = 2;

            [[nodiscard]] constexpr CxBufferFloat2() noexcept = default;

            [[nodiscard]] constexpr auto size() const noexcept { return b_data.size() / b_elements_per_item; }
            [[nodiscard]] constexpr bool empty() const noexcept { return b_data.empty(); }
            [[nodiscard]] constexpr auto capacity() const noexcept { return b_data.capacity(); };
            [[nodiscard]] constexpr auto raw_size() const noexcept { return b_data.size(); };

            constexpr void reserve(std::size_t) noexcept {}
            constexpr void harmonizeBufferType(auto&&) noexcept {}
            constexpr void dropServerBuffer() noexcept {}

            template <std::size_t ArrN>
            constexpr void store(std::array<float, ArrN> items)
            {
                static_assert(ArrN % b_elements_per_item == 0);
                b_data.insert(b_data.end(), items.begin(), items.end());
            }

            constexpr void store(float item1, float item2) { b_data.insert(b_data.end(), {item1, item2}); }

            constexpr void store(const Pt pt) { store(pt.x, pt.y); }
            constexpr void store(X x, Y y) { store(static_cast<float>(Value(x)), static_cast<float>(Value(y))); }
            constexpr void store(X x, float y) { store(static_cast<float>(Value(x)), y); }
            constexpr void store(float x, Y y) { store(x, static_cast<float>(Value(y))); }

            constexpr void createServerBuffer(GLenum) {}

            constexpr void clear() noexcept { b_data.clear(); }
        };

        struct CxBufferClr
        {
            std::vector<uint8_t>         b_data;
            static constexpr std::size_t b_elements_per_item = 4;

            [[nodiscard]] constexpr CxBufferClr() noexcept = default;

            [[nodiscard]] constexpr auto size() const noexcept { return b_data.size() / b_elements_per_item; }
            [[nodiscard]] constexpr bool empty() const noexcept { return b_data.empty(); }
            [[nodiscard]] constexpr auto capacity() const noexcept { return b_data.capacity(); };
            [[nodiscard]] constexpr auto raw_size() const noexcept { return b_data.size(); };

            constexpr void reserve(std::size_t) noexcept {}
            constexpr void harmonizeBufferType(auto&&) noexcept {}
            constexpr void dropServerBuffer() noexcept {}

        private:
            constexpr void store(uint8_t r, uint8_t g, uint8_t b, uint8_t a)
            { b_data.insert(b_data.end(), {r, g, b, a}); }

        public:
            constexpr void store(const Clr color)
            { store(color.r, color.g, color.b, color.a); }

            template <std::size_t ArrN>
            constexpr void store(std::array<Clr, ArrN> clrs)
            {
                std::array<uint8_t, ArrN*4> data{};
                auto data_it = data.begin();
                for (auto clr : clrs) {
                    *data_it++ = clr.r;
                    *data_it++ = clr.g;
                    *data_it++ = clr.b;
                    *data_it++ = clr.a;
                }
                b_data.insert(b_data.end(), data.begin(), data.end());
            }

            template <std::size_t ArrN>
            constexpr void store(Clr clr)
            {
                std::array<uint8_t, ArrN*4> data{};
                auto data_it = data.begin();
                for (std::size_t n = 0; n < ArrN; ++n) {
                    *data_it++ = clr.r;
                    *data_it++ = clr.g;
                    *data_it++ = clr.b;
                    *data_it++ = clr.a;
                }
                b_data.insert(b_data.end(), data.begin(), data.end());
            }

            constexpr void createServerBuffer(GLenum) {}

            constexpr void clear() noexcept { b_data.clear(); }
        };

        CxBufferFloat2 vertices, coordinates, underline_vertices;
        CxBufferClr colors, underline_colors;

        [[nodiscard]] constexpr CxRenderCache() noexcept = default;

        constexpr void clear() noexcept {
            vertices.clear();
            coordinates.clear();
            colors.clear();
            underline_vertices.clear();
            underline_colors.clear();
        }
    };

    // tests that StoreGlyphImpl does something
    static_assert([]() {
        CxRenderCache cache;
        StoreGlyphImpl(cache, CLR_WHITE, Pt0, Font::Glyph{}, 0, 0);
        return !cache.colors.empty();
    }());

    // tests that StoreGlyph does something
    static_assert([]() {
        CxRenderCache cache;
        StoreGlyph(Pt0, Font::Glyph{}, GlyphOffsets{}, GlyphSizesDescent{},
                   Font::RenderState{CLR_WHITE}, cache);
        return !cache.vertices.empty();
    }());
#endif
}

X Font::RenderText(Pt pt, const std::string_view text, const RenderState& render_state) const
{
    const X orig_x = pt.x;

    glBindTexture(GL_TEXTURE_2D, m_texture->OpenGLId());

    shared_cache.clear();

    const GlyphOffsets go{m_italics_offset, m_shadow_offset, m_super_sub_offset};
    const GlyphSizesDescent gsd{m_descent, m_height, Y{static_cast<int>(m_underline_height)},
                                Y{static_cast<int>(m_underline_offset)}};

    for (auto text_it = text.begin(); text_it != text.end();) {
        const uint32_t c = utf8::next(text_it, text.end());
        const auto it = m_glyphs.find(c);
        if (it == m_glyphs.end()) {
            pt.x += m_space_width; // move forward by the extent of the character when a whitespace or unprintable glyph is requested
        } else {
            StoreGlyph(pt, it->second, go, gsd, render_state, shared_cache);
            pt.x += it->second.advance; // TODO: pass in format, maybe do tab stuff here?
        }
    }

    // creating server buffers here can lead to too much CPU and GPU synchronization in driver,
    // does not make sense if those buffers are always getting recreated here
    // rather than stored for reuse in separate rendering step
    //shared_cache.vertices.createServerBuffer();
    //shared_cache.coordinates.createServerBuffer();
    //shared_cache.colors.createServerBuffer();
    RenderCachedText(shared_cache);

    return pt.x - orig_x;
}

void Font::RenderText(Pt ul, Pt lr, const Flags<TextFormat> format,
                      const LineVec& line_data, RenderState& render_state) const
{
    RenderText(ul, lr, format, line_data, render_state, 0, CP0, line_data.size(),
               line_data.empty() ? CP0 : CPSize(line_data.back().glyph_data.size()));
}

void Font::RenderText(Pt ul, Pt lr, const Flags<TextFormat> format,
                      const LineVec& line_data, RenderState& render_state,
                      std::size_t begin_line, CPSize begin_char,
                      std::size_t end_line, CPSize end_char) const
{
    PreRenderText(ul, lr, format, line_data, render_state,
                  begin_line, begin_char, end_line, end_char, shared_cache);
    RenderCachedText(shared_cache);
}

void Font::PreRenderText(Pt ul, Pt lr, const Flags<TextFormat> format,
                         RenderCache& cache, const LineVec& line_data,
                         RenderState& render_state) const
{
    PreRenderText(ul, lr, format, line_data, render_state, 0, CP0, line_data.size(),
                  line_data.empty() ? CP0 : CPSize(line_data.back().glyph_data.size()), cache);
}

namespace {
    constexpr X LineOriginX(const X left, const X right, const X line_width, const Alignment align) noexcept
    {
        const X middle = left + (right - left)/2;
        return (align & ALIGN_LEFT) ? left :
            (align & ALIGN_RIGHT) ? (right - line_width) :
            (align & ALIGN_CENTER) ? (middle - line_width/2) :
            left;
    }

    constexpr Y LineOriginY(const Y top, const Y bottom, const Flags<TextFormat> format,
                            const Y font_lineskip, const Y font_height,
                            std::size_t end_line, std::size_t begin_line) noexcept
    {
        const int num_lines_less_1 = static_cast<int>(end_line) - static_cast<int>(begin_line) - 1;
        const Y rendered_height = font_height + num_lines_less_1*font_lineskip;
        const Y middle = top + (bottom - top)/2;

        return (format & FORMAT_TOP) ? top :
            (format & FORMAT_BOTTOM) ? (bottom - rendered_height) :
            (format & FORMAT_VCENTER) ? (middle - rendered_height/2) :
            top;
    }

    constexpr Y LinePosY(const Y origin, const std::size_t line_num,
                         const std::size_t begin_line, const Y lineskip) noexcept
    { return origin + (static_cast<int>(line_num) - static_cast<int>(begin_line)) * lineskip; }
}


namespace {
    std::pair<std::array<GLubyte, 4u>, bool> TagParamsToColor(const std::vector<Font::Substring>& params) {
        std::array<GLubyte, 4u> retval{0, 0, 0, 255};
        const auto param_count = std::min(retval.size(), params.size());

#if defined(__cpp_lib_to_chars)
        for (std::size_t n = 0u; n < param_count; ++n) {
            const auto& param{params[n]};
            if (param.empty())
                return {retval, false};
            auto ec = std::from_chars(param.data(), param.data() + param.size(), retval[n]).ec;
            if (ec != std::errc())
                return {retval, false};
        }
#else
        for (std::size_t n = 0u; n < param_count; ++n) {
            const auto& param{params[n]};
            if (param.empty())
                return {retval, false};
            retval[n] = Clr::CharsToUInt8(param);
        }
#endif

        return {retval, true};
    }

    CONSTEXPR_FONT void HandleTag(Font::Substring tag_name, bool is_close_tag,
                                  const std::vector<Font::Substring>& params,
                                  Font::RenderState& render_state)
    {
        using RS = Font::RenderState;
        const auto open_close = is_close_tag ? RS::IncDir::LESS : RS::IncDir::MORE;

        if (tag_name == Font::ITALIC_TAG) {
            render_state.HandleTag(RS::TagType::ITALICS, open_close);

        } else if (tag_name == Font::UNDERLINE_TAG) {
            render_state.HandleTag(RS::TagType::UNDERLINE, open_close);

        } else if (tag_name == Font::SHADOW_TAG) {
            render_state.HandleTag(RS::TagType::SHADOW, open_close);

        } else if (tag_name == Font::SUPERSCRIPT_TAG) {
            render_state.HandleTag(RS::TagType::SUPER, open_close);

        } else if (tag_name == Font::SUBSCRIPT_TAG) {
            render_state.HandleTag(RS::TagType::SUB, open_close);

        } else if (tag_name == Font::RGBA_TAG) {
            if (is_close_tag) {
                // Popping is ok also for an empty color stack.
                render_state.PopColor();

            } else {
                auto [color, well_formed_tag] = TagParamsToColor(params);
                if (well_formed_tag) {
#if defined(__cpp_lib_is_constant_evaluated) && (!defined(__clang_major__) || (__clang_major__ >= 14))
                    if (!std::is_constant_evaluated())
#endif
                        glColor4ubv(color.data());
                    render_state.PushColor(color);
                }
                /*else {
                    std::cerr << "GG::Font : Encountered malformed <rgba> formatting tag from text";
                    std::cerr << " ... tag_name: " << tag_name << " ... params (" << params.size() << ") :";
                    for (const auto& p : params)
                        std::cerr << " (" << p.size() << "):" << p;
                    std::cerr << std::endl;
                }*/
            }
        } else if (tag_name == Font::RESET_TAG) {
            render_state.Reset();
        }
    }

    template <typename TagsVec>
    CONSTEXPR_FONT void HandleTags(const TagsVec& tags, Font::RenderState& render_state)
    {
        for (const auto& tag : tags)
            HandleTag(tag.tag_name, tag.IsCloseTag(), tag.params, render_state);
    }

    template <typename RenderCacheType, typename GlyphMap>
    CONSTEXPR_FONT void PreRenderImpl(const Y y_origin, const Y lineskip, const X left, const X right,
                                      const GlyphOffsets go, const GlyphSizesDescent gsd,
                                      const Font::LineVec& lines, const GlyphMap& glyphs,
                                      const std::size_t begin_line, const CPSize begin_char,
                                      const std::size_t end_line, const CPSize end_char,
                                      RenderCacheType& cache, Font::RenderState& render_state)
    {
        for (std::size_t i = begin_line; i < std::min(lines.size(), end_line); ++i) {
            const auto& line = lines[i];
            if (line.Empty())
                continue;

            const auto& line_char_data = line.glyph_data;
            const CPSize cd_size{line_char_data.size()};

            const Y y = LinePosY(y_origin, i, begin_line, lineskip);

            const X x_origin = LineOriginX(left, right, line.Width(), line.justification);
            const CPSize start = (i != begin_line) ? CP0 : std::min(begin_char, cd_size - CP1);
            const CPSize end = (i != end_line - 1) ? cd_size : std::min(end_char, cd_size);
            //X x = x_origin;

            //std::cout << "PreRender line " << i << " from CPSize: " << Value(start)
            //          << " to " << Value(end) << " at:";

            for (auto cp_idx = start; cp_idx < end; ++cp_idx) {
                const auto& line_char = line_char_data[Value(cp_idx)];
                HandleTags(line_char.tags, render_state);

                if (line_char.code_point == WIDE_NEWLINE ||
                    line_char.code_point == WIDE_CR ||
                    line_char.code_point == WIDE_FF) [[unlikely]]
                { continue; }

                const auto it = glyphs.find(line_char.code_point);
                if (it != glyphs.end()) {
                    const X prev_extent = (cp_idx == CP0) ? X0 : line_char_data[Value(cp_idx - CP1)].extent;
                    const X x = x_origin + prev_extent;
                    const auto& glyph = it->second;

                    StoreGlyph(Pt(x, y), glyph, go, gsd, render_state, cache);
                }
            }
        }
    }
}

#if defined(__cpp_lib_constexpr_vector) && defined(__cpp_lib_constexpr_string) && (__cpp_lib_constexpr_string >= 201907L)
namespace {
    // tests HandleTags via RenderState after processing text with unclosed tags
    constexpr auto test_handletags = []() {
        const std::string test_text(TEST_TEXT_WITH_TAGS);
        const auto elems = TestTextElems(test_text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto lines = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        CxRenderCache cache;
        Font::RenderState state{CLR_WHITE};
        PreRenderImpl(Y0, Y{8}, X0, X{80}, GlyphOffsets{}, GlyphSizesDescent{},
                      lines, dummy_glyph_map, 0u, CP0, lines.size(), CPSize(lines.back().glyph_data.size()),
                      cache, state);

        return (test_text == "default<i>ital<u>_ul_it_</i>   _just_ul_</u>\nsecond line<i><sup>is") &&
               state.CurrentColor() == CLR_WHITE && state.UseItalics() && !state.UseShadow() &&
               !state.DrawUnderline() && state.SuperSubShift() == 1;
    };
    static_assert(test_handletags());

    // tests glyph layout with multiple lines into render cache
    constexpr auto test_multiline_prerender_colours_count = []() {
        const std::string text(multi_line_text);
        const auto elems = ElementsForMultiLineText(text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto lines = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        CxRenderCache cache;
        Font::RenderState state{CLR_WHITE};
        PreRenderImpl(Y0, Y{8}, X0, X{80}, GlyphOffsets{}, GlyphSizesDescent{},
                      lines, dummy_glyph_map, 0u, CP0, lines.size(), CPSize(lines.back().glyph_data.size()),
                      cache, state);

        return cache.colors.size();
    }();
    static_assert(test_multiline_prerender_colours_count == 6u*4u); // 6 glyphs with 4 verts each
}
#endif



void Font::PreRenderText(Pt ul, Pt lr, const Flags<TextFormat> format,
                         const LineVec& line_data, RenderState& render_state,
                         std::size_t begin_line, CPSize begin_char,
                         std::size_t end_line, CPSize end_char,
                         RenderCache& cache) const
{
    const Y y_origin = LineOriginY(ul.y, lr.y, format, m_lineskip, m_height, end_line, begin_line);

    static constexpr auto to_char_data_size = [](const auto& line) noexcept { return line.glyph_data.size(); };
    std::size_t glyph_count = std::transform_reduce(std::next(line_data.begin(), begin_line),
                                                    std::next(line_data.begin(), end_line),
                                                    0u, std::plus{}, to_char_data_size);
    cache.clear();

    //if (line_data.size() > 1) {
    //    std::cout << "\nPreRenderText lines " << begin_line << " to " << end_line << "...\n";
    //    for (std::size_t i = begin_line; i < end_line; ++i) {
    //        const LineData& line = line_data[i];
    //        const CPSize line_start_glyph_idx = (i == begin_line) ? begin_char : CP0;
    //        const CPSize line_end_glyph_idx = (i + 1 == end_line) ? end_char : CPSize(line.glyph_data.size());
    //
    //        std::cout << "  line: " << i << " glyphs: " << Value(line_start_glyph_idx)
    //                  << " to " << Value(line_end_glyph_idx) << " : ";
    //        for (CPSize idx = line_start_glyph_idx; idx < line_end_glyph_idx; ++idx) {
    //            const auto cp = line.glyph_data[Value(idx)].code_point;
    //            std::cout << (cp < 128 ? static_cast<char>(cp) : '~');
    //        }
    //        std::cout << "\n";
    //    }
    //}

    cache.coordinates.reserve(glyph_count*4);
    cache.vertices.reserve(glyph_count*4);
    cache.colors.reserve(glyph_count*4);


    const GlyphOffsets go{m_italics_offset, m_shadow_offset, m_super_sub_offset};
    const GlyphSizesDescent gsd{m_descent, m_height, Y{static_cast<int>(m_underline_height)},
                                Y{static_cast<int>(m_underline_offset)}};

    PreRenderImpl(y_origin, m_lineskip, ul.x, lr.x, go, gsd, line_data, m_glyphs,
                  begin_line, begin_char, end_line, end_char, cache, render_state);

    // at the time of writing this comment, this call tends to happen on shared_cache,
    // tightly coupled with RenderFromCache, so there is bit too much GPU+CPU synchronization if
    // those buffers aren't really used as a cache for static rendering and instead are recreated
    // every Render
    //
    // either way, may as well let the caller decide whether they want server buffers or not
    // (if PreRenderText and RenderCachedText were actually split so buffers would not be recreated every Render,
    // then it could make sense to have server buffers for fairly static text rendering, but it can be left to
    // whoever created given RenderCache to decide if it is worth it or not in their case)
    //cache.vertices.createServerBuffer();
    //cache.coordinates.createServerBuffer();
    //cache.colors.createServerBuffer();
}

void Font::RenderCachedText(RenderCache& cache) const
{
    glBindTexture(GL_TEXTURE_2D, m_texture->OpenGLId());

    glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);

    cache.vertices.activate();
    cache.coordinates.activate();
    cache.colors.activate();
    glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(cache.vertices.size()));

    glBindTexture(GL_TEXTURE_2D, 0);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);

    if (!cache.underline_vertices.empty()) {
        cache.underline_vertices.activate();
        cache.underline_colors.activate();
        glDrawArrays(GL_QUADS, 0, static_cast<GLsizei>(cache.underline_vertices.size()));
    }

    glPopClientAttrib();
}

void Font::ProcessLineTagsBefore(const LineData::GlyphDataVec& glyph_data,
                                 RenderState& render_state, CPSize end_char)
{
    const auto end_char_idx = std::min(Value(end_char), glyph_data.size());
    for (std::size_t j = 0; j < end_char_idx; ++j)
        HandleTags(glyph_data.at(j).tags, render_state);
}

void Font::ProcessLineTags(const LineData::GlyphDataVec& glyph_data, RenderState& render_state)
{ ProcessLineTagsBefore(glyph_data, render_state, static_cast<CPSize>(glyph_data.size())); }

void Font::ProcessTagsBefore(const LineVec& line_data, RenderState& render_state,
                             std::size_t begin_line, CPSize begin_char)
{
    if (line_data.empty())
        return;
    begin_line = std::min(begin_line, line_data.size());

    for (std::size_t i = 0; i <= begin_line; ++i) {
        const auto& glyph_data = line_data.at(i).glyph_data;
        const CPSize cd_size{glyph_data.size()};
        const auto line_end_char = (i == begin_line && begin_char <= cd_size) ? begin_char : cd_size;
        ProcessLineTagsBefore(glyph_data, render_state, line_end_char);
    }
}

void Font::ProcessTags(const LineVec& line_data, RenderState& render_state)
{ ProcessTagsBefore(line_data, render_state, std::numeric_limits<std::size_t>::max(), std::numeric_limits<CPSize>::max()); }

std::string Font::StripTags(std::string_view text)
{
    const std::string text_str{text};

    std::string retval;
    if (text.empty())
        return retval;
    retval.reserve(text.size());

    // scan through matched markup and text, saving only the non-tag-text
    xpr::sregex_iterator it(text_str.begin(), text_str.end(), TAGGED_TEXT_PARSER);
    const xpr::sregex_iterator end_it;

    for (; it != end_it; ++it) {
        auto& text_match = (*it)[text_tag_idx];
        if (text_match.matched) {
            retval.append(text_match.first, text_match.second);

        } else {
            auto& whitespace_match = (*it)[whitespace_tag_idx];
            if (whitespace_match.matched)
                retval.append(whitespace_match.first, whitespace_match.second);
        }
    }

    return retval;
}

Pt Font::TextExtent(const LineVec& line_data, Y lineskip, Y height) noexcept
{ return GetExtent(line_data, lineskip, height); }

void Font::RegisterKnownTags(std::vector<std::string_view> tags)
{ tag_handler.Insert(std::move(tags)); }

void Font::ThrowBadGlyph(const std::string& format_str, uint32_t c)
{
    boost::format format(isprint(c) ? "%c" : "U+%x");
    throw BadGlyph(boost::io::str(boost::format(format_str) % boost::io::str(format % c)));
}

namespace DebugOutput {
    void PrintParseResults(const std::vector<Font::TextElement>& text_elements) {
        std::cout << "results of parse:\n";
        for (const auto& elem : text_elements) {
            if (elem.IsTag()) {
                std::cout << "FormattingTag\n    text=\"" << elem.text << "\" (@ "
                          << static_cast<const void*>(elem.text.data()) << ")\n    widths=";
                for (const auto width : elem.widths)
                    std::cout << width << " ";
                std::cout << "\n    whitespace=" << elem.IsWhiteSpace() << "\n    newline="
                          << elem.IsNewline() << "\n    params=\n";
                for (const auto& param : elem.params)
                    std::cout << "        \"" << param << "\"\n";
                std::cout << "    tag_name=\"" << elem.tag_name << "\"\n    close_tag="
                          << elem.IsCloseTag() << "\n";

            } else {
                std::cout << "TextElement\n    text=\"" << elem.text << "\" (@ "
                          << static_cast<const void*>(elem.text.data()) << ")\n    widths=";
                for (const auto width : elem.widths)
                    std::cout << width << " ";
                std::cout << "\n    whitespace=" << elem.IsWhiteSpace() << "\n    newline=" << elem.IsNewline() << "\n";
            }
            std::cout << "    string_size=" << Value(elem.StringSize()) << "\n";
            std::cout << "\n";
        }
        std::cout << std::endl;
    }

    void PrintLineBreakdown(const std::string& text, const Flags<TextFormat> format,
                            const X box_width, const Font::LineVec& line_data)
    {
        std::cout << "Font::DetermineLines(text=\"" << text << "\" (@ "
                  << static_cast<const void*>(text.c_str()) << ") format="
                  << format << " box_width=" << Value(box_width) << ")" << std::endl;

        std::cout << "Line breakdown:\n";
        for (std::size_t i = 0; i < line_data.size(); ++i) {
            auto& glyph_data = line_data.at(i).glyph_data;

            std::cout << "Line " << i << ":\n    extents=";
            for (const auto& character : glyph_data)
                std::cout << Value(character.extent) << " ";
            std::cout << "\n    string indices=";
            for (const auto& character : glyph_data)
                std::cout << Value(character.string_index) << " ";
            std::cout << "\n    code point indices=";
            for (const auto& character : glyph_data)
                std::cout << Value(character.code_point_index) << " ";
            std::cout << "\n    chars on line: \"";
            for (const auto& character : glyph_data)
                std::cout << text[Value(character.string_index)];
            std::cout << "\"\n";

            for (std::size_t j = 0; j < glyph_data.size(); ++j) {
                for (auto& tag_elem : glyph_data.at(j).tags) {
                    std::cout << "FormattingTag @" << j;
                    std::cout << "\n    whitespace=" << tag_elem.IsWhiteSpace()
                              << "\n    newline=" << tag_elem.IsNewline() << "\n    params=\n";
                    for (const auto& param : tag_elem.params)
                        std::cout << "        \"" << param << "\"\n";
                    std::cout << "    tag_name=\"" << tag_elem.tag_name << "\"\n    close_tag="
                              << tag_elem.IsCloseTag() << "\n";
                }
            }
            std::cout << "    justification=" << line_data.at(i).justification << "\n" << std::endl;
        }
    }
}

namespace {
    using boost::xpressive::sregex_iterator;
    using TextElement = Font::TextElement;
    using Substring = Font::Substring;

    std::vector<TextElement> EPFTTTE(const std::string& text, const Flags<TextFormat> format,
                                     const Font::GlyphMap& glyphs, X space_width, X tab_width,
                                     sregex_iterator it, X x)
    {
        std::vector<TextElement> text_elements;
        text_elements.reserve(text.size() * ((text.size() < 500u) ? 10u : 4u));

#if defined(__cpp_using_enum)
        using enum TextElement::TextElementType;
#else
        static constexpr auto OPEN_TAG = TextElement::TextElementType::OPEN_TAG;
        static constexpr auto CLOSE_TAG = TextElement::TextElementType::CLOSE_TAG;
        static constexpr auto WHITESPACE = TextElement::TextElementType::WHITESPACE;
        static constexpr auto NEWLINE = TextElement::TextElementType::NEWLINE;
#endif

        const sregex_iterator end_it;
        for (; it != end_it; ++it) {
            const auto& it_elem = *it;

            if (it_elem[text_tag_idx].matched) {
                auto matched_text = Substring(text, it_elem[text_tag_idx]);
                if (!matched_text.empty())
                    text_elements.emplace_back(matched_text); // Basic text element.

            } else if (it_elem[open_bracket_tag_idx].matched) {
                // Open XML tag.
                Substring text_substr{text, it_elem[full_regex_tag_idx]};
                Substring tag_name_substr{text, it_elem[tag_name_tag_idx]};

                // Check open tags for submatches which are parameters.
                // For example, a color tag might have RGB parameters.
                const auto& nested_results{it_elem.nested_results()};
                std::vector<Substring> params;
                if (1 < nested_results.size()) {
                    params.reserve(nested_results.size() - 1);
                    for (auto nested_it = std::next(nested_results.begin()); nested_it != nested_results.end(); ++nested_it)
                    {
                        const auto& nested_elem = *nested_it;
                        params.emplace_back(text, nested_elem[full_regex_tag_idx]);
                    }
                }

                text_elements.emplace_back(text_substr, tag_name_substr, std::move(params), OPEN_TAG);

            } else if (it_elem[close_bracket_tag_idx].matched) {
                // Close XML tag
                Substring text_substr{text, it_elem[full_regex_tag_idx]};
                Substring tag_name_substr{text, it_elem[tag_name_tag_idx]};

                text_elements.emplace_back(text_substr, tag_name_substr, CLOSE_TAG);

            } else if (it_elem[whitespace_tag_idx].matched) {
                // Whitespace element
                Substring text_substr{text, it_elem[full_regex_tag_idx]};
                const auto& ws_elem = text_elements.emplace_back(text_substr, WHITESPACE);
                const char last_char = ws_elem.text.empty() ? static_cast<char>(0) : *std::prev(ws_elem.text.end());

                // If the last character of a whitespace element is a line ending then create a
                // newline TextElement.
                if (last_char == '\n' || last_char == '\f' || last_char == '\r')
                    text_elements.emplace_back(NEWLINE);
            }
        }

        // fill in the widths of code points in each TextElement
        const bool expand_tabs = format & FORMAT_LEFT;
        SetTextElementWidths(text, text_elements, glyphs, space_width, tab_width, expand_tabs);

#if DEBUG_DETERMINELINES
        DebugOutput::PrintParseResults(text_elements);
#endif

        return text_elements;
    }
}

std::vector<Font::TextElement>
Font::ExpensiveParseFromTextToTextElements(const std::string& text, const Flags<TextFormat> format,
                                           const GlyphMap& glyphs, int8_t space_width, int8_t tab_width)
{
    if (text.empty())
        return {};

    const auto& regex = (format & FORMAT_IGNORETAGS) ? WHITESPACE_OR_TEXT : TAGGED_TEXT_PARSER;

    xpr::sregex_iterator it(text.begin(), text.end(), regex);
    return EPFTTTE(text, format, glyphs, X{space_width}, X{tab_width}, it, X0);
}

#if defined(__cpp_lib_constexpr_string) && (__cpp_lib_constexpr_string >= 201907L)
namespace {
#  if defined(__cpp_lib_constexpr_vector)
    constexpr auto lines_and_lengths = []() {
        const std::string test_text(TEST_TEXT_WITH_TAGS);
        const auto elems = TestTextElems(test_text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        return std::array<std::size_t, 3>{line_data.size(), line_data.at(0).glyph_data.size(), line_data.at(1).glyph_data.size()};
    }();
    static_assert(lines_and_lengths == std::array<std::size_t, 3>{2, 30, 13});

    constexpr auto test_text_tags_line0 = []() {
        const std::string test_text(TEST_TEXT_WITH_TAGS);
        const auto elems = TestTextElems(test_text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        const auto& cd0 = line_data.front().glyph_data;
        std::array<char, 30> tag_names0{0};
        for (std::size_t char_idx = 0u; char_idx < std::min(tag_names0.size(), cd0.size()); ++char_idx) {
            const auto& tags = cd0.at(char_idx).tags;
            if (!tags.empty())
                if (!tags.front().tag_name.empty())
                    tag_names0[char_idx] = tags.front().tag_name.data()[0];
        }
        return tag_names0;
    }();
    static_assert(test_text_tags_line0.size() == 30);

    static_assert(std::array<std::array<int, 2>, 3>{0} == std::array<std::array<int, 2>, 3>{{{0,0}, {0,0}, {0,0}}});

    constexpr auto test_text_tags_line1 = []() {
        const std::string test_text(TEST_TEXT_WITH_TAGS);
        const auto elems = TestTextElems(test_text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        const auto& cd1 = line_data.at(1).glyph_data;
        std::array<std::array<char, 2>, 13> tag_names1{{{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0}}};
        for (std::size_t char_idx = 0u; char_idx < std::min(tag_names1.size(), cd1.size()); ++char_idx) {
            const auto& tags = cd1.at(char_idx).tags;
            if (!tags.empty()) {
                if (!tags.front().tag_name.empty())
                    tag_names1[char_idx][0] = tags.front().tag_name.data()[0];
                if (tags.size() > 1) {
                    if (!tags.back().tag_name.empty())
                        tag_names1[char_idx][1] = tags.back().tag_name.data()[0];
                }
            }
        }
        return tag_names1;
    }();

    constexpr std::array<std::array<char, 2>, 13> test_text_tags_line1_expected{{
        {'u',0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {0,0}, {'i','s'}, {0,0}}};
    static_assert(test_text_tags_line1.size() == test_text_tags_line1_expected.size());
    static_assert(test_text_tags_line1 == test_text_tags_line1_expected);

    constexpr auto test_text_str_idxs_chars = []() {
        const std::string test_text(TEST_TEXT_WITH_TAGS);
        const auto elems = TestTextElems(test_text);
        const auto fmt = FORMAT_LEFT | FORMAT_TOP;
        const auto line_data = AssembleLineData(fmt, GG::X(99999), 4u, elems, u8next_fn);

        const auto& cd0 = line_data.at(0).glyph_data;
        const auto& cd1 = line_data.at(1).glyph_data;

        constexpr std::size_t out_lim = 30u + 13u;
        std::array<StrSize, out_lim> test_text_str_idxs{S0};
        std::array<char, out_lim + 1u> test_text_chars{0};

        std::size_t out_idx = 0;

        const auto lim0 = cd0.size();
        for (std::size_t char_data_idx = 0u; char_data_idx < lim0 && out_idx < out_lim; ++char_data_idx, ++out_idx) {
            const auto str_idx = cd0.at(char_data_idx).string_index;
            test_text_str_idxs[out_idx] = str_idx;
            test_text_chars[out_idx] = test_text.at(Value(str_idx));
        }

        const auto lim1 = cd1.size();
        for (std::size_t char_data_idx = 0u; char_data_idx < lim1 && out_idx < out_lim; ++char_data_idx, ++out_idx) {
            const auto str_idx = cd1.at(char_data_idx).string_index;
            test_text_str_idxs[out_idx] = str_idx;
            test_text_chars[out_idx] = test_text.at(Value(str_idx));
        }

        return std::pair(test_text_str_idxs, test_text_chars);
    }();
    constexpr std::string_view test_text_chars(test_text_str_idxs_chars.second.data(), 43);
    static_assert(test_text_chars.size() == 43 && test_text_chars == "defaultital_ul_it_   _just_ul_second lineis");

    constexpr auto test_text_str_idxs = test_text_str_idxs_chars.first;
    static_assert(test_text_str_idxs.size() == 43);
    constexpr auto idxs_expected = []() {
        std::array<uint8_t, test_text_str_idxs.size()> temp{
             0,1,2,3,4,5,6,             // default
             10,11,12,13,               // ital
             17,18,19,20,21,22,23,      // _ul_ital_
             28,29,30,                  // "   "
             31,32,33,34,35,36,37,38,39,// _just_ul_
             45,46,47,48,49,50,         // second
             51,                        // " "
             52,53,54,55,               // line
             64,65                      // is
        };
        std::array<StrSize, test_text_str_idxs.size()> rv{};
        for (std::size_t idx = 0; idx < rv.size(); ++idx)
            rv[idx] = StrSize(temp[idx]);
        return rv;
    }();
    static_assert(static_cast<decltype(test_text_str_idxs)>(idxs_expected) == test_text_str_idxs);
#  endif
}
#endif

Font::LineVec Font::DetermineLines(
    const std::string& text, Flags<TextFormat> format, X box_width,
    const std::vector<TextElement>& text_elements) const
{
    // HACK - Workaround for #2166
    // On OSX, right clicking an unowned planet at game start may result in utf8::invalid_utf8 or utf8::not_enough_room
    if (!utf8::is_valid(text.begin(), text.end())) {
        std::cerr << "Invalid UTF8 in text: " << text;
        return {};
    }

 #if DEBUG_DETERMINELINES
    auto line_data = AssembleLineData(format, box_width, m_space_width, text_elements);
    DebugOutput::PrintLineBreakdown(text, format, box_width, line_data);
    return line_data;
#else
    return AssembleLineData(format, box_width, m_space_width, text_elements);
#endif
}


StrSize GG::StringIndexOfLineAndGlyph(std::size_t line, CPSize index, const Font::LineVec& line_data)
{ return StringIndexFromLineAndGlyphInLines(line, index, line_data).first; }

namespace {
    StrSize StringIndexOfCodePointInLines(CPSize index, const Font::LineVec& line_data)
    { return S0; } // TODO!
}

StrSize GG::StringIndexOfCodePoint(CPSize index, const Font::LineVec& line_data)
{ return StringIndexOfCodePointInLines(index, line_data); }

namespace {
    StrSize StringIndexOfLineAndCodePointInLines(std::size_t line, CPSize cp_index, const Font::LineVec& line_data)
    { return S0; } // TODO!
}

StrSize GG::StringIndexOfLineAndCodePoint(std::size_t line, CPSize cp_index, const Font::LineVec& line_data)
{ return StringIndexOfLineAndCodePointInLines(line, cp_index, line_data); }

FT_Error Font::GetFace(FT_Face& face)
{
    std::scoped_lock ft_lock{freetype_mutex};
    return FT_New_Face(GetFreeTypeLibrary(), m_font_filename.c_str(), 0, std::addressof(face));
}

FT_Error Font::GetFace(const uint8_t* file_contents, const std::size_t file_sz, FT_Face& face)
{
    std::scoped_lock ft_lock{freetype_mutex};
    return FT_New_Memory_Face(GetFreeTypeLibrary(), file_contents, file_sz, 0, std::addressof(face));
}

void Font::CheckFace(FT_Face face, FT_Error error)
{
    if (error || !face)
        throw BadFile("Face object created from \"" + PathToString(m_font_filename) + "\" was invalid");
    if (!FT_IS_SCALABLE(face)) {
        throw UnscalableFont("Attempted to create font \"" + PathToString(m_font_filename) +
                             "\" with uscalable font face");
    }
}

void Font::Init(FT_Face& face)
{
    if (!m_pt_sz)
        throw InvalidPointSize("Attempted to create font \"" + PathToString(m_font_filename) + "\" with 0 point size");

    // Set the character size and use default 72 DPI
    if (FT_Set_Char_Size(face, 0, static_cast<signed long>(m_pt_sz * 64), 0, 0)) // if error is returned
        throw BadPointSize("Could not set font size while attempting to create font \"" + PathToString(m_font_filename) + "\"");

    // Get the scalable font metrics for this font
    const auto scale = face->size->metrics.y_scale;
    m_ascent = Y(static_cast<int>(face->size->metrics.ascender / 64.0)); // convert from fixed-point 26.6 format
    m_descent = Y(static_cast<int>(face->size->metrics.descender / 64.0)); // convert from fixed-point 26.6 format
    m_height = m_ascent - m_descent + 1;
    m_lineskip = Y(static_cast<int>(face->size->metrics.height / 64.0));
    // underline info
    m_underline_offset = std::floor(FT_MulFix(face->underline_position, scale) / 64.0);
    m_underline_height = std::ceil(FT_MulFix(face->underline_thickness, scale) / 64.0);
    if (m_underline_height < 1.0)
        m_underline_height = 1.0;

    // italics info
    m_italics_offset = ITALICS_FACTOR * m_height / 2.0;
    // shadow info
    m_shadow_offset = 1.0;
    // super/subscript
    m_super_sub_offset = m_height / 4.0;

    // we always need these whitespace, number, and punctuation characters
    std::vector<std::pair<uint32_t, uint32_t>> range_vec(
        PRINTABLE_ASCII_NONALPHA_RANGES.begin(),
        PRINTABLE_ASCII_NONALPHA_RANGES.end());

    // add ASCII letter characters or user-specified scripts to them,
    // if the user specifies a specific set of characters
    if (m_charsets.empty()) {
        range_vec.insert(range_vec.end(),
                         PRINTABLE_ASCII_ALPHA_RANGES.begin(),
                         PRINTABLE_ASCII_ALPHA_RANGES.end());
    } else {
        for (std::size_t i = 0; i < m_charsets.size(); ++i)
            range_vec.emplace_back(m_charsets[i].m_first_char, m_charsets[i].m_last_char);
    }

    // Get maximum texture size, limited to 1024 wide (just for font texture)
    GLint GL_TEX_MAX_SIZE{1};
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &GL_TEX_MAX_SIZE);
    const std::size_t TEX_MAX_WIDTH = std::min<GLint>(2 << 9, GL_TEX_MAX_SIZE);
    const std::size_t TEX_MAX_HEIGHT = GL_TEX_MAX_SIZE;

    std::vector<std::pair<uint32_t, TempGlyphData>> temp_glyph_data;
    temp_glyph_data.reserve(1000); // rough guesstimate

    // Start with width and height of 16,
    // increase them as needed.
    // We will lay out the glyphs on the texture side by side
    // until the width would reach TEX_MAX_SIZE, then go to the next row.
    // QUESTION: Would a more square-like shape be better for the texture?
    Buffer2d<uint16_t> buffer(X{16}, Y{16}, 0);

    X x = X0;
    Y y = Y0;
    X max_x = X0;
    Y max_y = Y0;
    for (const auto& [low, high] : range_vec) {
        for (uint32_t c = low; c < high; ++c) {
            // skip already-existing glphys
            if (std::any_of(temp_glyph_data.begin(), temp_glyph_data.end(),
                            [c](const auto& tgd) noexcept { return tgd.first == c; }))
            { continue; }
            const auto generated = GenerateGlyph(face, c);
            if (!generated)
                continue;

            // copy glyph images
            const FT_Bitmap& glyph_bitmap = face->glyph->bitmap;
            if ((glyph_bitmap.width > TEX_MAX_WIDTH) || (glyph_bitmap.rows > TEX_MAX_HEIGHT))
                ThrowBadGlyph("GG::Font::Init : Glyph too large for buffer'%1%'", c); // catch broken fonts

            if (static_cast<std::size_t>(Value(x)) + glyph_bitmap.width >= TEX_MAX_WIDTH) { // start a new row of glyph images
                if (x > max_x) max_x = x;
                x = X0;
                y = max_y;
            }
            if (static_cast<std::size_t>(Value(y)) + glyph_bitmap.rows >= TEX_MAX_HEIGHT) {
                // We cannot make the texture any larger. The font does not fit.
                ThrowBadGlyph("GG::Font::Init : Face too large for buffer. First glyph to no longer fit: '%1%'", c);
            }
            if (y + Y(glyph_bitmap.rows) > max_y)
                max_y = y + Y(glyph_bitmap.rows + 1); //Leave a one pixel gap between glyphs

            uint8_t* const src_start = glyph_bitmap.buffer;
            // Resize buffer to fit new data
            buffer.at(x + X(glyph_bitmap.width), y + Y(glyph_bitmap.rows)) = 0;

            for (unsigned int row = 0; row < glyph_bitmap.rows; ++row) {
                uint8_t* src = src_start + row * glyph_bitmap.pitch;
                uint16_t* dst = std::addressof(buffer.get(x, y + Y(row)));
                // Rows are always contiguous, so we can copy along a row using simple incrementation
                for (unsigned int col = 0; col < glyph_bitmap.width; ++col) {
#ifdef __BIG_ENDIAN__
                    *dst++ = *src++ | (255 << 8); // big-endian uses different byte ordering
#else
                    *dst++ = (*src++ << 8) | 255; // alpha is the value from glyph_bitmap; luminance is always 100% white
#endif
                }
            }

            // record info on how to find and use this glyph later
            int16_t y_offset = static_cast<int16_t>(Value(m_height - 1 + m_descent - face->glyph->bitmap_top));
            int16_t left_b = static_cast<int16_t>(std::ceil(face->glyph->metrics.horiBearingX / 64.0));
            int16_t adv = static_cast<int16_t>(std::ceil(face->glyph->metrics.horiAdvance / 64.0));

            static constexpr int16_t int8max = std::numeric_limits<int8_t>::max();
            static constexpr int16_t int8min = std::numeric_limits<int8_t>::min();
            if (y_offset > int8max) {
                std::cout << "glyph " << c << " y offset too big: " << y_offset;
                y_offset = int8max;
            }
            if (y_offset < int8min) {
                std::cout << "glyph " << c << " y offset too small: " << y_offset;
                y_offset = int8min;
            }
            if (left_b > int8max) {
                std::cout << "glyph " << c << " left bearing too big: " << left_b;
                left_b = int8max;
            }
            if (left_b < int8min) {
                std::cout << "glyph " << c << " left bearing too small: " << left_b;
                left_b = int8min;
            }
            if (adv > int8max) {
                std::cout << "glyph " << c << " advance too big: " << adv;
                adv = int8max;
            }
            if (adv < int8min) {
                std::cout << "glyph " << c << " advance too small: " << adv;
                adv = int8min;
            }

            temp_glyph_data.emplace_back(std::piecewise_construct,
                                         std::forward_as_tuple(c),
                                         std::forward_as_tuple(
                                             Pt(x, y),
                                             Pt(x + X(glyph_bitmap.width), y + Y(glyph_bitmap.rows)),
                                             static_cast<int8_t>(y_offset),
                                             static_cast<int8_t>(left_b),
                                             static_cast<int8_t>(adv)));

            // advance buffer write-position
            x += X(glyph_bitmap.width + 1); //Leave a one pixel gap between glyphs
        }
    }

    buffer.MakePowerOfTwo();

    // create opengl texture from buffer
    m_texture = std::make_shared<Texture>();
    m_texture->Init(buffer.BufferWidth(), buffer.BufferHeight(),
                    (uint8_t*)buffer.Buffer(), GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, 2);

    GetTextureManager().StoreTexture(m_texture, PathToString(m_font_filename) + " " + std::to_string(m_pt_sz) + " pts");

    // create Glyph objects from temp glyph data
    for (const auto& [codepoint, glyph_data] : temp_glyph_data) {
        m_glyphs[codepoint] = Glyph(glyph_data.ul, glyph_data.lr, glyph_data.y_offset,
                                    glyph_data.left_b, glyph_data.adv, m_texture);
    }

    // record the width of the space character
    const auto glyph_it = m_glyphs.find(WIDE_SPACE);
    m_space_width = (glyph_it != m_glyphs.end()) ? glyph_it->second.advance : m_pt_sz;
}

bool Font::GenerateGlyph(FT_Face face, uint32_t ch)
{
    bool retval = true;

    // load the glyph
    if (!face)
        throw BadFace("GG::Font::GetGlyphBitmap : invalid font or font face");

    FT_UInt index = FT_Get_Char_Index(face, ch);
    if (index) {
        if (FT_Load_Glyph(face, index, FT_LOAD_DEFAULT)) {
            // loading of a glpyh failed so we replace it with
            // the 'Replacement Character' at codepoint 0xFFFD
            FT_UInt tmp_index = FT_Get_Char_Index(face, 0xFFFD);
            if (FT_Load_Glyph(face, tmp_index, FT_LOAD_DEFAULT))
                ThrowBadGlyph("GG::Font::GetGlyphBitmap : Freetype could not load the glyph for character '%1%'", ch);
        }

        FT_GlyphSlot glyph = face->glyph;

        // render the glyph
        if (FT_Render_Glyph(glyph, ft_render_mode_normal))
            ThrowBadGlyph("GG::Font::GetGlyphBitmap : Freetype could not render the glyph for character '%1%'", ch);
    } else {
        retval = false;
    }

    return retval;
}

std::vector<uint8_t> Font::GetFileContents(const std::filesystem::path& font_filename) {
    std::ifstream in(font_filename, std::ios::binary);
    if (!in)
        throw BadFile("Could not open font file \"" + PathToString(font_filename) + "\"");
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

bool Font::IsDefaultFont() const noexcept
{ return m_font_filename == StyleFactory::DefaultFontName(); }

std::shared_ptr<const Font> Font::GetDefaultFont(uint16_t pts)
{ return GUI::GetGUI()->GetStyleFactory().DefaultFont(pts); }


///////////////////////////////////////
// class GG::FontManager
///////////////////////////////////////
const std::shared_ptr<const Font> FontManager::EMPTY_FONT{std::make_shared<const Font>("", 0)};

void FontManager::FreeFont(const std::filesystem::path& font_filename, uint16_t pts)
{
    auto it = FontLookup(font_filename, pts);
    if (it != m_rendered_fonts.end())
        m_rendered_fonts.erase(it);
}

FontManager& GG::GetFontManager()
{
    static FontManager manager;
    return manager;
}
