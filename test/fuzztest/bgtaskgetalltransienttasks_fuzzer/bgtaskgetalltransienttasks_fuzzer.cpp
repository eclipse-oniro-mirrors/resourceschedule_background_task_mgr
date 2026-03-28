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

#include "bgtaskgetalltransienttasks_fuzzer.h"
#include "securec.h"

#include "background_task_mgr_service.h"
#include "bg_transient_task_mgr.h"
#include "device_info_manager.h"
#include "timer_manager.h"
#include "decision_maker.h"
#include "key_info.h"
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
        datas.WriteBuffer(data, size);
        datas.RewindRead(0);
        MessageParcel reply;
        MessageOption option;
        if (!g_isOnstarted) {
            g_runner = AppExecFwk::EventRunner::Create(BGTASK_SERVICE_NAME);
            DelayedSingleton<BgTransientTaskMgr>::GetInstance()->Init(g_runner);
            g_isOnstarted = true;
        }

        auto bgTransientTaskMgr = DelayedSingleton<BgTransientTaskMgr>::GetInstance();
        if (bgTransientTaskMgr) {
            if (!bgTransientTaskMgr->decisionMaker_) {
                bgTransientTaskMgr->deviceInfoManeger_ = std::make_shared<DeviceInfoManager>();
                bgTransientTaskMgr->timerManager_ = std::make_shared<TimerManager>(
                    DelayedSingleton<BackgroundTaskMgrService>::GetInstance().get(), g_runner);
                bgTransientTaskMgr->decisionMaker_ = std::make_shared<DecisionMaker>(
                    bgTransientTaskMgr->timerManager_, bgTransientTaskMgr->deviceInfoManeger_);
            }
            bgTransientTaskMgr->isReady_.store(true);

            int32_t mockUid = IPCSkeleton::GetCallingUid();
            int32_t mockPid = IPCSkeleton::GetCallingPid();
            auto mockKeyInfo = std::make_shared<KeyInfo>("com.mock.pkg", mockUid, mockPid);
            bgTransientTaskMgr->keyInfoMap_[1] = mockKeyInfo;
            
            if (bgTransientTaskMgr->decisionMaker_) {
                bgTransientTaskMgr->decisionMaker_->GetQuota(mockKeyInfo);
                bgTransientTaskMgr->decisionMaker_->GetRemainingDelayTime(mockKeyInfo, 1);
            }

            int32_t remainingQuota = 0;
            std::vector<std::shared_ptr<DelaySuspendInfo>> list;
            bgTransientTaskMgr->GetAllTransientTasks(remainingQuota, list);
        }

        uint32_t code = static_cast<uint32_t>(IBackgroundTaskMgrIpcCode::COMMAND_GET_ALL_TRANSIENT_TASKS);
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
