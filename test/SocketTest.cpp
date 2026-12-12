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
#include <znc/Socket.h>
#include <znc/Threads.h>
#include <znc/znc.h>

#ifdef HAVE_THREADED_DNS

namespace {

class CTestSock : public CZNCSock {
  public:
    CTestSock(bool& bDestroyed, bool& bGotError)
        : m_bDestroyed(bDestroyed), m_bGotError(bGotError) {}
    ~CTestSock() override { m_bDestroyed = true; }

    void SockError(int iErrno, const CString& sDescription) override {
        m_bGotError = true;
    }

  private:
    bool& m_bDestroyed;
    bool& m_bGotError;
};

class SocketTest : public ::testing::Test {
  protected:
    // CZNCSock reads the SSL settings off the CZNC instance in its
    // constructor, so one has to exist for the whole test.
    SocketTest() { CZNC::CreateInstance(); }
    ~SocketTest() override { CZNC::DestroyInstance(); }
};

}  // namespace

// DelSockByAddr() while the DNS of a connect is still in flight means the
// owner of the socket is gone, e.g. a module which is being unloaded. The
// socket must not be touched when the resolver reports back, which for a
// CSocket would mean dereferencing the already freed CModule in ~CSocket().
TEST_F(SocketTest, DnsErrorAfterSocketWasRemoved) {
    bool bDestroyed = false;
    bool bGotError = false;
    CSockManager Manager;
    CTestSock* pSock = new CTestSock(bDestroyed, bGotError);

    // 127.0.0.1 resolves to IPv4 only and ::1 to IPv6 only, so this ends in
    // the error path without asking any DNS server.
    Manager.Connect("127.0.0.1", 6667, "test::dns", 60, false, "::1", pSock);
    Manager.DelSockByAddr(pSock);

    // One job for the bindhost, one for the target.
    CThreadPool::Get().handlePipeReadable();
    CThreadPool::Get().handlePipeReadable();

    EXPECT_FALSE(bGotError);
    EXPECT_FALSE(bDestroyed);

    // Nobody owns the socket anymore, so this test has to clean it up. The
    // check keeps a regression from turning into a double free here.
    if (!bDestroyed) delete pSock;
}

#endif
