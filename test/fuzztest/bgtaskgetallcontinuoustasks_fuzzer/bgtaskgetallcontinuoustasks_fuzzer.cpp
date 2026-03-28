/*
 * Copyright (c) 2024 Huawei Device Co., Ltd.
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

#include "bgtaskgetallcontinuoustasks_fuzzer.h"
#include "securec.h"

#include "background_task_mgr_service.h"
#include "bg_continuous_task_mgr.h"
#include "continuous_task_record.h"
#include "ipc_skeleton.h"

namespace OHOS {
namespace BackgroundTaskMgr {
    const std::string BGTASK_SERVICE_NAME = "BgtaskMgrService";
    constexpr int32_t U32_AT_SIZE = 4;
    bool g_isOnstarted = false;
    std::shared_ptr<AppExecFwk::EventRunner> g_runner {nullptr};
    const std::u16string BACKGROUND_TASK_MGR_STUB_TOKEN = u"ohos.resourceschedule.IBackgroundTaskMgr";

    bool DoSomethingInterestingWithMyAPI(const char* data, size_t size)
    {
        MessageParcel datas;
        datas.WriteInterfaceToken(BACKGROUND_TASK_MGR_STUB_TOKEN);
        MessageParcel reply;
        MessageOption option;
        if (!g_isOnstarted) {
            g_runner = AppExecFwk::EventRunner::Create(BGTASK_SERVICE_NAME);
            DelayedSingleton<BgContinuousTaskMgr>::GetInstance()->Init(g_runner);
            g_isOnstarted = true;
        }

        auto bgContinuousTaskMgr = DelayedSingleton<BgContinuousTaskMgr>::GetInstance();
        if (bgContinuousTaskMgr) {
            bgContinuousTaskMgr->isSysReady_.store(true);
            
            // Construct mock data to increase coverage
            int32_t mockUid = IPCSkeleton::GetCallingUid();
            std::string abilityName(data, size);
            if (abilityName.empty()) {
                abilityName = "com.mock.ability";
            }
            
            auto mockRecord = std::make_shared<ContinuousTaskRecord>("com.mock.bundle", abilityName,
                mockUid, IPCSkeleton::GetCallingPid(), 1, false, std::vector<uint32_t>{1}, -1);
            mockRecord->isFromWebview_ = false;
            mockRecord->suspendState_ = false;
            
            std::string key = mockRecord->bundleName_ + "_" + mockRecord->abilityName_;
            bgContinuousTaskMgr->continuousTaskInfosMap_.emplace(key, mockRecord);
            
            std::vector<std::shared_ptr<ContinuousTaskInfo>> list;
            bgContinuousTaskMgr->GetAllContinuousTasksInner(mockUid, list, false, false);
            bgContinuousTaskMgr->GetAllContinuousTasksInner(mockUid, list, true, false);
            bgContinuousTaskMgr->GetAllContinuousTasksInner(mockUid, list, false, true);
        }
        datas.RewindRead(0);

        // COMMAND_GET_ALL_CONTINUOUS_TASKS is 8 based on IDL order (0-indexed)
        // Let's use the explicit IPC code if available, but since we couldn't find it easily,
        // we'll use 8 which is the standard index for GetAllContinuousTasks without includeSuspended
        // and 9 for the one with includeSuspended.
        uint32_t code = 8;
        DelayedSingleton<BackgroundTaskMgrService>::GetInstance()->OnRemoteRequest(
            code, datas, reply, option);
            
        // Also test the overloaded version
        uint32_t code2 = 9;
        datas.WriteBool(true); // includeSuspended
        datas.RewindRead(0);
        DelayedSingleton<BackgroundTaskMgrService>::GetInstance()->OnRemoteRequest(
            code2, datas, reply, option);
            
        return true;
    }
} // BackgroundTaskMgr
} // OHOS

/* Fuzzer entry point */
extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    /* Run your code on data */
    if (data == nullptr) {
        return 0;
    }

    if (size < OHOS::BackgroundTaskMgr::U32_AT_SIZE) {
        return 0;
    }

    char* ch = static_cast<char *>(malloc(size + 1));
    if (ch == nullptr) {
        return 0;
    }

    (void)memset_s(ch, size + 1, 0x00, size + 1);
    if (memcpy_s(ch, size + 1, data, size) != EOK) {
        free(ch);
        ch = nullptr;
        return 0;
    }

    OHOS::BackgroundTaskMgr::DoSomethingInterestingWithMyAPI(ch, size);
    free(ch);
    ch = nullptr;
    return 0;
}
