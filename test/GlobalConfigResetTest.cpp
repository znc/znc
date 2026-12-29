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

#include <gtest/gtest.h>
#include <znc/FileUtils.h>
#include <znc/znc.h>

#include <unistd.h>

// Rehashing rebuilt the global state from the file, but an option the file no
// longer sets kept its previous runtime value, so removing a directive and
// running /znc rehash diverged from a fresh start on the same config.
// RehashConfig() is the same entry /znc rehash takes.
class GlobalConfigResetTest : public ::testing::Test {
  protected:
    GlobalConfigResetTest() { CZNC::CreateInstance(); }
    ~GlobalConfigResetTest() override { CZNC::DestroyInstance(); }

    void SetUp() override {
        char sTemplate[] = "/tmp/znc-rehash-test-XXXXXX";
        int fd = mkstemp(sTemplate);
        ASSERT_GE(fd, 0);
        close(fd);
        m_sConfigFile = sTemplate;
        m_sDataDir = m_sConfigFile + ".data";
        CZNC::Get().InitDirs("znc", m_sDataDir);
        // ReadConfig() refuses a file without a version, and LoadListeners()
        // needs one Listener; both would fail the load before the options are
        // read. The rest of each config is the part under test.
        m_sVersionLine =
            "Version = " + CString(VERSION_MAJOR) + "." + CString(VERSION_MINOR) +
            "\n";
        // Bind to a Unix socket instead of a TCP port: the load needs one
        // Listener, and a port would have to be free on the host, which a shared
        // or restricted CI box cannot promise.
        m_sCommon = "<Listener listener>\n\tPath = " + m_sConfigFile + ".sock\n</Listener>\n";
        CZNC::Get().ParseConfig(m_sConfigFile, m_sError);
    }

    void TearDown() override {
        unlink((m_sConfigFile + ".sock").c_str());
        unlink(m_sConfigFile.c_str());
        rmdir(m_sDataDir.c_str());
    }

    // ParseConfig() showed the file once; rewriting it and rehashing is what a
    // live reload does.
    bool Rehash(const CString& sContents) {
        CFile file;
        if (!file.Open(m_sConfigFile, O_WRONLY | O_TRUNC)) return false;
        CString sFull = m_sVersionLine + m_sCommon + sContents;
        if (file.Write(sFull) != sFull.length()) return false;
        file.Close();
        return CZNC::Get().RehashConfig(m_sError);
    }

    CString m_sConfigFile;
    CString m_sDataDir;
    CString m_sVersionLine;
    CString m_sCommon;
    CString m_sError;
};

TEST_F(GlobalConfigResetTest, ScalarsRevertToDefaultsWhenRemoved) {
    ASSERT_TRUE(Rehash("HideVersion = true\n"
                       "ProtectWebSessions = false\n"
                       "AuthOnlyViaModule = true\n"
                       "AnonIPLimit = 0\n"
                       "MaxBufferSize = 42\n"
                       "StatusPrefix = ~\n"
                       "ConfigWriteDelay = 7\n"))
        << m_sError;

    EXPECT_TRUE(CZNC::Get().GetHideVersion());
    EXPECT_FALSE(CZNC::Get().GetProtectWebSessions());
    EXPECT_TRUE(CZNC::Get().GetAuthOnlyViaModule());
    EXPECT_EQ(0u, CZNC::Get().GetAnonIPLimit());
    EXPECT_EQ(42u, CZNC::Get().GetMaxBufferSize());
    EXPECT_EQ("~", CZNC::Get().GetStatusPrefix());
    EXPECT_EQ(7u, CZNC::Get().GetConfigWriteDelay());

    // The same instance, rehashed against a config that no longer carries the
    // directives: every one of them has to fall back to its default.
    ASSERT_TRUE(Rehash("")) << m_sError;

    EXPECT_FALSE(CZNC::Get().GetHideVersion());
    EXPECT_TRUE(CZNC::Get().GetProtectWebSessions());
    EXPECT_FALSE(CZNC::Get().GetAuthOnlyViaModule());
    EXPECT_EQ(10u, CZNC::Get().GetAnonIPLimit());
    EXPECT_EQ(500u, CZNC::Get().GetMaxBufferSize());
    EXPECT_TRUE(CZNC::Get().GetStatusPrefix().empty());
    EXPECT_EQ(0u, CZNC::Get().GetConfigWriteDelay());
}

TEST_F(GlobalConfigResetTest, ValuesInTheConfigStillWin) {
    ASSERT_TRUE(Rehash("HideVersion = true\n")) << m_sError;
    ASSERT_TRUE(CZNC::Get().GetHideVersion());

    // A rehash that keeps the directive must not lose it to the reset.
    ASSERT_TRUE(Rehash("HideVersion = true\nMaxBufferSize = 123\n"))
        << m_sError;

    EXPECT_TRUE(CZNC::Get().GetHideVersion());
    EXPECT_EQ(123u, CZNC::Get().GetMaxBufferSize());
    EXPECT_EQ(10u, CZNC::Get().GetAnonIPLimit());
}

// SetZNCPath() gives the certificate a default under the data directory rather
// than leaving it empty, and the listeners resolve it through
// GetPemLocation(). Deleting the directive must come back to that default, not
// to an empty path, which GetPemLocation() would turn into "/".
TEST_F(GlobalConfigResetTest, CertificateFallsBackToTheDataDirectoryDefault) {
    const CString sDefaultPem = CZNC::Get().GetZNCPath() + "/znc.pem";

    ASSERT_TRUE(Rehash("SSLCertFile = /tmp/other.pem\n")) << m_sError;
    EXPECT_EQ("/tmp/other.pem", CZNC::Get().GetSSLCertFile());

    ASSERT_TRUE(Rehash("")) << m_sError;
    EXPECT_EQ(sDefaultPem, CZNC::Get().GetSSLCertFile());
    EXPECT_EQ(sDefaultPem, CZNC::Get().GetPemLocation());
    // The key and DH parameter locations fall back to the certificate's own
    // path while their own directives are absent.
    EXPECT_EQ(sDefaultPem, CZNC::Get().GetKeyLocation());
    EXPECT_EQ(sDefaultPem, CZNC::Get().GetDHParamLocation());
}
