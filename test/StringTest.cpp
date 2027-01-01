/*
 * Copyright (C) 2004-2026 ZNC, see the NOTICE file for details.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <znc/ZNCString.h>

#include <limits>

using ::testing::ElementsAre;
using ::testing::IsEmpty;

class EscapeTest : public ::testing::Test {
  protected:
    void testEncode(const CString& in, const CString& expectedOut,
                    const CString& sformat) {
        CString::EEscape format = CString::ToEscape(sformat);
        CString out;

        SCOPED_TRACE("Format: " + sformat);

        // Encode, then decode again and check we still got the same string
        out = in.Escape_n(CString::EASCII, format);
        EXPECT_EQ(out, expectedOut);
        out = out.Escape_n(format, CString::EASCII);
        EXPECT_EQ(out, in);
    }

    void testString(const CString& in, const CString& url, const CString& html,
                    const CString& sql, const CString& tag) {
        SCOPED_TRACE("String: " + in);

        testEncode(in, url, "URL");
        testEncode(in, html, "HTML");
        testEncode(in, sql, "SQL");
        testEncode(in, tag, "MSGTAG");
    }
};

TEST_F(EscapeTest, Test) {
    // clang-format off
    //          input     url          html             sql         msgtag
    testString("abcdefg","abcdefg",   "abcdefg",       "abcdefg",   "abcdefg");
    testString("\n\t\r", "%0A%09%0D", "\n\t\r",        "\\n\\t\\r", "\\n\t\\r");
    testString("'\"",    "%27%22",    "'&quot;",       "\\'\\\"",   "'\"");
    testString("&<>",    "%26%3C%3E", "&amp;&lt;&gt;", "&<>",       "&<>");
    testString(" ;",     "+%3B",      " ;",            " ;",        "\\s\\:");
    // clang-format on
    EXPECT_EQ(CString("a&lt.b&gt;c").Escape_n(CString::EHTML, CString::EASCII),
              "a&lt.b>c");
    // A lone escape character at the end of a value has nothing to escape.
    // It is dropped, which is what the IRCv3 message-tags spec asks for, and
    // not turned into a NUL byte.
    EXPECT_EQ(CString("abc\\").Escape_n(CString::EMSGTAG, CString::EASCII),
              "abc");
    EXPECT_EQ(CString("abc\\").Escape_n(CString::ESQL, CString::EASCII), "abc");
    EXPECT_EQ(CString("abc\\").Escape_n(CString::ENAMEDFMT, CString::EASCII),
              "abc");
    EXPECT_EQ(CString("\\").Escape_n(CString::EMSGTAG, CString::EASCII), "");
}

TEST(StringTest, Bool) {
    EXPECT_TRUE(CString(true).ToBool());
    EXPECT_FALSE(CString(false).ToBool());
}

TEST(StringTest, ToNumber) {
    EXPECT_EQ(CString("123").ToShort(), 123);
    EXPECT_EQ(CString("123").ToUShort(), 123);
    EXPECT_EQ(CString("123").ToInt(), 123);
    EXPECT_EQ(CString("123").ToUInt(), 123u);
    EXPECT_EQ(CString("123").ToLong(), 123);
    EXPECT_EQ(CString("123").ToULong(), 123u);
    EXPECT_EQ(CString("123").ToLongLong(), 123);
    EXPECT_EQ(CString("123").ToULongLong(), 123u);

    EXPECT_EQ(CString("-123").ToShort(), -123);
    EXPECT_EQ(CString("-123").ToInt(), -123);
    EXPECT_EQ(CString("-123").ToLong(), -123);
    EXPECT_EQ(CString("-123").ToLongLong(), -123);

    // Same leniency as atoi()
    EXPECT_EQ(CString("").ToUInt(), 0u);
    EXPECT_EQ(CString("abc").ToUInt(), 0u);
    EXPECT_EQ(CString(" +42abc").ToUInt(), 42u);
    EXPECT_EQ(CString(" -42abc").ToInt(), -42);
}

// The limits themselves are converted exactly, and what is outside of them
// becomes the nearest limit.
template <typename T>
static void TestToNumberLimits(T (CString::*pTo)() const) {
    const CString sMin(std::numeric_limits<T>::min());
    const CString sMax(std::numeric_limits<T>::max());

    EXPECT_EQ((sMin.*pTo)(), std::numeric_limits<T>::min());
    EXPECT_EQ((sMax.*pTo)(), std::numeric_limits<T>::max());

    // Out of range of T, and out of range of every type
    for (CString sDigits : {sMax + "0", std::string(50, '9')}) {
        EXPECT_EQ((sDigits.*pTo)(), std::numeric_limits<T>::max()) << sDigits;
        const CString sNegative = "-" + sDigits;
        EXPECT_EQ((sNegative.*pTo)(), std::numeric_limits<T>::min())
            << sNegative;
    }
}

TEST(StringTest, ToNumberLimits) {
    TestToNumberLimits(&CString::ToShort);
    TestToNumberLimits(&CString::ToUShort);
    TestToNumberLimits(&CString::ToInt);
    TestToNumberLimits(&CString::ToUInt);
    TestToNumberLimits(&CString::ToLong);
    TestToNumberLimits(&CString::ToULong);
    TestToNumberLimits(&CString::ToLongLong);
    TestToNumberLimits(&CString::ToULongLong);

    // Just above the limit used to wrap around to a small number
    EXPECT_EQ(CString("65537").ToUShort(), 65535);
    EXPECT_EQ(CString("4294967297").ToUInt(), 4294967295u);
}

TEST(StringTest, ToNumberNegativeToUnsigned) {
    for (CString s : {"-1", " -1", "-65535", "-4294967295"}) {
        EXPECT_EQ(s.ToUShort(), 0) << s;
        EXPECT_EQ(s.ToUInt(), 0u) << s;
        EXPECT_EQ(s.ToULong(), 0u) << s;
        EXPECT_EQ(s.ToULongLong(), 0u) << s;
    }
}

#define CS(s) (CString((s), sizeof(s) - 1))

TEST(StringTest, Cmp) {
    CString s = "Bbb";

    EXPECT_EQ(s, CString("Bbb"));
    EXPECT_LT(CString("Aaa"), s);
    EXPECT_GT(CString("Ccc"), s);
    EXPECT_EQ(s.StrCmp("Bbb"), 0);
    EXPECT_GT(0, s.StrCmp("bbb"));
    EXPECT_LT(0, s.StrCmp("Aaa"));
    EXPECT_GT(0, s.StrCmp("Ccc"));
    EXPECT_EQ(s.CaseCmp("Bbb"), 0);
    EXPECT_EQ(s.CaseCmp("bbb"), 0);
    EXPECT_LT(0, s.CaseCmp("Aaa"));
    EXPECT_GT(0, s.CaseCmp("Ccc"));

    EXPECT_TRUE(s.Equals("bbb"));
    EXPECT_FALSE(s.Equals("bbb", true));
    EXPECT_FALSE(s.Equals("bb"));
}

TEST(StringTest, Wild) {
    EXPECT_TRUE(CString::WildCmp("", "", CString::CaseSensitive));
    EXPECT_TRUE(CString::WildCmp("", "", CString::CaseInsensitive));

    EXPECT_FALSE(CString::WildCmp("*a*b*c*", "xy", CString::CaseSensitive));
    EXPECT_FALSE(CString::WildCmp("*a*b*c*", "xy", CString::CaseInsensitive));

    EXPECT_TRUE(CString::WildCmp("*!?bar@foo", "I_am!~bar@foo",
                                 CString::CaseSensitive));
    EXPECT_TRUE(CString::WildCmp("*!?bar@foo", "I_am!~bar@foo",
                                 CString::CaseInsensitive));

    EXPECT_FALSE(CString::WildCmp("*!?BAR@foo", "I_am!~bar@foo",
                                  CString::CaseSensitive));
    EXPECT_TRUE(CString::WildCmp("*!?BAR@foo", "I_am!~bar@foo",
                                 CString::CaseInsensitive));

    EXPECT_TRUE(CString::WildCmp("*a*b*c*", "abc", CString::CaseSensitive));
    EXPECT_TRUE(CString::WildCmp("*a*b*c*", "abc", CString::CaseInsensitive));

    EXPECT_FALSE(CString::WildCmp("*A*b*c*", "abc", CString::CaseSensitive));
    EXPECT_TRUE(CString::WildCmp("*A*b*c*", "abc", CString::CaseInsensitive));

    EXPECT_FALSE(CString::WildCmp("*a*b*c*", "Abc", CString::CaseSensitive));
    EXPECT_TRUE(CString::WildCmp("*a*b*c*", "Abc", CString::CaseInsensitive));

    EXPECT_TRUE(CString::WildCmp("*a*b*c*", "axbyc", CString::CaseSensitive));
    EXPECT_TRUE(CString::WildCmp("*a*b*c*", "axbyc", CString::CaseInsensitive));

    EXPECT_FALSE(CString::WildCmp("*a*B*c*", "AxByC", CString::CaseSensitive));
    EXPECT_TRUE(CString::WildCmp("*a*B*c*", "AxByC", CString::CaseInsensitive));
}

TEST(StringTest, Case) {
    CString x = CS("xx");
    CString X = CS("XX");
    EXPECT_EQ(x.AsUpper(), X);
    EXPECT_EQ(X.AsLower(), x);
}

TEST(StringTest, Replace) {
    EXPECT_EQ(CString("(a()a)").Replace_n("a", "b"), "(b()b)");
    EXPECT_EQ(CString("(a()a)").Replace_n("a", "b", "(", ")"), "(a()b)");
    EXPECT_EQ(CString("(a()a)").Replace_n("a", "b", "(", ")", true), "a(b)");

    // An empty needle must return the input unchanged with a 0 count
    // instead of looping forever appending sWith (#2009).
    CString sStr = "abc";
    EXPECT_EQ(CString::Replace(sStr, "", "X"), 0u);
    EXPECT_EQ(sStr, "abc");

    sStr = "";
    EXPECT_EQ(CString::Replace(sStr, "", "X"), 0u);
    EXPECT_EQ(sStr, "");

    EXPECT_EQ(CString("abc").Replace_n("", "X"), "abc");
}

TEST(StringTest, Misc) {
    EXPECT_EQ(CString("Hello, I'm Bob").Ellipsize(9), "Hello,...");
    EXPECT_EQ(CString("Hello, I'm Bob").Ellipsize(90), "Hello, I'm Bob");
    EXPECT_EQ(CString("Hello, I'm Bob").Ellipsize(2), "..");

    EXPECT_EQ(CS("Xyz").Left(2), "Xy");
    EXPECT_EQ(CS("Xyz").Left(20), "Xyz");

    EXPECT_EQ(CS("Xyz").Right(2), "yz");
    EXPECT_EQ(CS("Xyz").Right(20), "Xyz");
}

TEST(StringTest, Split) {
    EXPECT_EQ(CS("a b c").Token(0), "a");
    EXPECT_EQ(CS("a b c").Token(1), "b");
    EXPECT_EQ(CS("a b c").Token(100), "");
    EXPECT_EQ(CS("a b c").Token(1, true), "b c");
    EXPECT_EQ(CS("a  c").Token(1), "c");
    EXPECT_EQ(CS("a  c").Token(1, false, " ", true), "");
    EXPECT_EQ(CS("a  c").Token(1, false, "  "), "c");
    EXPECT_EQ(CS("a   c").Token(1, false, "  "), " c");
    EXPECT_EQ(CS("a    c").Token(1, false, "  "), "c");
    EXPECT_EQ(CS("a (b c) d").Token(1, false, " ", false, "(", ")"), "b c");
    EXPECT_EQ(CS("a (b c) d").Token(1, false, " ", false, "(", ")", false),
              "(b c)");
    EXPECT_EQ(CS("a (b c) d").Token(2, false, " ", false, "(", ")", false),
              "d");

    VCString vexpected;
    VCString vresult;

    vexpected.push_back("a");
    vexpected.push_back("b");
    vexpected.push_back("c");
    CS("a b c").Split(" ", vresult);
    EXPECT_EQ(vresult, vexpected);

    MCString mexpected = {{"a", "b"}, {"c", "d"}};
    MCString mresult;

    CS("a=x&c=d&a=b").URLSplit(mresult);
    EXPECT_EQ(mexpected, mresult) << "URLSplit";

    // Empty delimiter must not spin in the prefix-skip loop (#2009).
    // With nothing to split on, the whole input is returned as a single
    // element (or zero elements if the input itself is empty).
    VCString vempty;
    EXPECT_EQ(CS("abc").Split("", vempty, false), 1u);
    EXPECT_THAT(vempty, ElementsAre("abc"));
    EXPECT_EQ(CS("abc").Split("", vempty, true), 1u);
    EXPECT_THAT(vempty, ElementsAre("abc"));
    EXPECT_EQ(CS("").Split("", vempty, false), 0u);
    EXPECT_THAT(vempty, IsEmpty());
}

TEST(StringTest, NamedFormat) {
    MCString m = {{"a", "b"}};
    EXPECT_EQ(CString::NamedFormat(CS("\\{x{a}y{a}"), m), "{xbyb");
}

TEST(StringTest, Base64) {
    // Round-trip regression: encode/decode of normal text still works.
    CString sIn = "Hello, World!";
    CString sEncoded = sIn.Base64Encode_n();
    EXPECT_EQ(sEncoded, "SGVsbG8sIFdvcmxkIQ==");
    EXPECT_EQ(sEncoded.Base64Decode_n(), sIn);

    // All-zero bytes round-trip cleanly.
    CString sBin = CString("\0\0\0", 3);
    EXPECT_EQ(sBin.Base64Encode_n().Base64Decode_n(), sBin);

    // Inputs containing bytes outside the base64 alphabet must not invoke
    // undefined behaviour. base64_table maps such bytes to the sentinel
    // 0xff; the old code cast that to signed char (-1) and then evaluated
    // (c << 2) and (c << 6), both UB on signed shifts. Run under UBSan to
    // catch a regression of #2013.
    CString sInvalid;
    sInvalid += '\xff';
    sInvalid += '\xff';
    sInvalid += '\xff';
    sInvalid += '\xff';
    CString sOut;
    sInvalid.Base64Decode(sOut);  // must not crash or trigger UB

    // Mixed-validity input (a single non-alphabet byte inside a quad).
    // Split the literal so GCC does not parse \xff and the following A as
    // a single \xffA hex escape (out of range for char).
    CString sMixed = CString("AA\xff" "A", 4);
    sMixed.Base64Decode(sOut);  // must not crash or trigger UB
}

TEST(StringTest, Hash) {
    EXPECT_EQ(CS("").MD5(), "d41d8cd98f00b204e9800998ecf8427e");
    EXPECT_EQ(CS("a").MD5(), "0cc175b9c0f1b6a831c399e269772661");

    EXPECT_EQ(
        CS("").SHA256(),
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(
        CS("a").SHA256(),
        "ca978112ca1bbdcafac231b39a23dc4da786eff8147c4e72b9807785afee48bb");
}

TEST(StringTest, Equals) {
    EXPECT_TRUE(CS("ABC").Equals("abc"));
    EXPECT_TRUE(CS("ABC").Equals("abc", CString::CaseInsensitive));
    EXPECT_FALSE(CS("ABC").Equals("abc", CString::CaseSensitive));
    EXPECT_TRUE(CS("ABC").Equals("abc", false));  // deprecated
    EXPECT_FALSE(CS("ABC").Equals("abc", true));  // deprecated
}

TEST(StringTest, Find) {
    EXPECT_EQ(CString("Hello, I'm Bob").Find("Hello"), 0u);
    EXPECT_EQ(CString("Hello, I'm Bob").Find("Hello", CString::CaseInsensitive),
              0u);
    EXPECT_EQ(CString("Hello, I'm Bob").Find("Hello", CString::CaseSensitive),
              0u);

    EXPECT_EQ(CString("Hello, I'm Bob").Find("i'm"), 7u);
    EXPECT_EQ(CString("Hello, I'm Bob").Find("i'm", CString::CaseInsensitive),
              7u);
    EXPECT_EQ(CString("Hello, I'm Bob").Find("i'm", CString::CaseSensitive),
              CString::npos);
}

TEST(StringTest, StartsWith) {
    EXPECT_TRUE(CString("Hello, I'm Bob").StartsWith("Hello"));
    EXPECT_TRUE(CString("Hello, I'm Bob")
                    .StartsWith("Hello", CString::CaseInsensitive));
    EXPECT_TRUE(
        CString("Hello, I'm Bob").StartsWith("Hello", CString::CaseSensitive));

    EXPECT_TRUE(CString("Hello, I'm Bob").StartsWith("hello"));
    EXPECT_TRUE(CString("Hello, I'm Bob")
                    .StartsWith("hello", CString::CaseInsensitive));
    EXPECT_FALSE(
        CString("Hello, I'm Bob").StartsWith("hello", CString::CaseSensitive));
}

TEST(StringTest, EndsWith) {
    EXPECT_TRUE(CString("Hello, I'm Bob").EndsWith("Bob"));
    EXPECT_TRUE(
        CString("Hello, I'm Bob").EndsWith("Bob", CString::CaseInsensitive));
    EXPECT_TRUE(
        CString("Hello, I'm Bob").EndsWith("Bob", CString::CaseSensitive));

    EXPECT_TRUE(CString("Hello, I'm Bob").EndsWith("bob"));
    EXPECT_TRUE(
        CString("Hello, I'm Bob").EndsWith("bob", CString::CaseInsensitive));
    EXPECT_FALSE(
        CString("Hello, I'm Bob").EndsWith("bob", CString::CaseSensitive));
}

TEST(StringTest, Contains) {
    EXPECT_TRUE(CString("Hello, I'm Bob").Contains("Hello"));
    EXPECT_TRUE(
        CString("Hello, I'm Bob").Contains("Hello", CString::CaseInsensitive));
    EXPECT_TRUE(
        CString("Hello, I'm Bob").Contains("Hello", CString::CaseSensitive));

    EXPECT_TRUE(CString("Hello, I'm Bob").Contains("i'm"));
    EXPECT_TRUE(
        CString("Hello, I'm Bob").Contains("i'm", CString::CaseInsensitive));
    EXPECT_FALSE(
        CString("Hello, I'm Bob").Contains("i'm", CString::CaseSensitive));

    EXPECT_TRUE(CString("Hello, I'm Bob").Contains("i'm bob"));
    EXPECT_TRUE(CString("Hello, I'm Bob")
                    .Contains("i'm bob", CString::CaseInsensitive));
    EXPECT_FALSE(
        CString("Hello, I'm Bob").Contains("i'm bob", CString::CaseSensitive));
}

TEST(StringTest, StripControls) {
    // Strips reset colours
    EXPECT_EQ(CString("\x03test").StripControls(), "test");

    // Strips reset foreground and set new background colour
    EXPECT_EQ(CString("\x03,03test").StripControls(), "test");

    // Strips foreground and background colour
    EXPECT_EQ(CString("\x03\x30,03test").StripControls(), "test");

    // Strips reset
    EXPECT_EQ(CString("\x0Ftest").StripControls(), "test");

    // Strips reverse
    EXPECT_EQ(CString("\x12test").StripControls(), "test");

    // Strips bold
    EXPECT_EQ(CString("\x02test").StripControls(), "test");

    // Strips italics
    EXPECT_EQ(CString("\x16test").StripControls(), "test");

    // Strips underline
    EXPECT_EQ(CString("\x1Ftest").StripControls(), "test");
}
