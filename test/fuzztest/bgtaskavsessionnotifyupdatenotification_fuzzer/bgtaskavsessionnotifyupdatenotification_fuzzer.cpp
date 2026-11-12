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

#include "bgtaskavsessionnotifyupdatenotification_fuzzer.h"
#include "securec.h"

#include "background_task_mgr_service.h"
#include "bg_continuous_task_mgr.h"
#include "continuous_task_record.h"
#include "ipc_skeleton.h"
#include "background_mode.h"
#include "background_task_submode.h"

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
            
            int32_t mockUid = IPCSkeleton::GetCallingUid();
            int32_t mockPid = IPCSkeleton::GetCallingPid();
            
            // Construct mock record to hit the inner logic
            auto mockRecord = std::make_shared<ContinuousTaskRecord>("com.mock.bundle", "MockAbility",
                mockUid, mockPid, 1, false, std::vector<uint32_t>{1}, -1);
            mockRecord->audioDetectFail_ = true;
            std::string key = mockRecord->bundleName_ + "_" + mockRecord->abilityName_;
            bgContinuousTaskMgr->continuousTaskInfosMap_.emplace(key, mockRecord);

            // Branch 1: audioDetectFail_ is true, avsession detect failed and no notification is sent
            bgContinuousTaskMgr->AVSessionNotifyUpdateNotificationInner(mockUid, mockPid, true);

            // Branch 2: audioDetectFail_ is false, isPublish is false, submode contains AVSESSION_AUDIO_PLAYBACK
            mockRecord->audioDetectFail_ = false;
            mockRecord->bgSubModeIds_ = {BackgroundTaskSubmode::SUBMODE_AVSESSION_AUDIO_PLAYBACK};
            bgContinuousTaskMgr->AVSessionNotifyUpdateNotificationInner(mockUid, mockPid, false);
            
            // Branch 3: audioDetectFail_ is false, isPublish is false, only AUDIO_PLAYBACK mode
            mockRecord->bgSubModeIds_.clear();
            mockRecord->bgModeIds_ = {BackgroundMode::AUDIO_PLAYBACK};
            bgContinuousTaskMgr->AVSessionNotifyUpdateNotificationInner(mockUid, mockPid, false);
            
            // Branch 4: general case
            mockRecord->bgModeIds_ = {BackgroundMode::DATA_TRANSFER};
            bgContinuousTaskMgr->AVSessionNotifyUpdateNotificationInner(mockUid, mockPid, false);
            
            // Write data for IPC call
            datas.WriteInt32(mockUid);
            datas.WriteInt32(mockPid);
            datas.WriteBool(true);
            datas.RewindRead(0);
        }

        // COMMAND_AVSESSION_NOTIFY_UPDATE_NOTIFICATION is 24 based on IDL order
        uint32_t code = 24;
        DelayedSingleton<BackgroundTaskMgrService>::GetInstance()->OnRemoteRequest(
            code, datas, reply, option);
            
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
