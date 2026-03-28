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

#include "bgtaskgetallefficiencyresources_fuzzer.h"
#include "securec.h"

#include "background_task_mgr_service.h"
#include "bg_efficiency_resources_mgr.h"
#include "efficiency_resource_info.h"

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
            DelayedSingleton<BgEfficiencyResourcesMgr>::GetInstance()->Init(g_runner);
            g_isOnstarted = true;
        }

        auto bgEfficiencyResourcesMgr = DelayedSingleton<BgEfficiencyResourcesMgr>::GetInstance();
        if (bgEfficiencyResourcesMgr) {
            bgEfficiencyResourcesMgr->isSysReady_.store(true);
            std::vector<std::shared_ptr<EfficiencyResourceInfo>> resourceInfoList;
            bgEfficiencyResourcesMgr->GetAllEfficiencyResources(resourceInfoList);
            
            constexpr int32_t MOCK_UID = 100;
            constexpr int32_t MOCK_PID = 200;
            constexpr int32_t MOCK_TIME = 1000;
            
            // To increase coverage, directly call the inner method with mock data
            std::string reason(data, size);
            auto mockInfo = std::make_shared<EfficiencyResourceInfo>(1, true, MOCK_TIME, reason, true, false);
            mockInfo->SetUid(MOCK_UID);
            mockInfo->SetPid(MOCK_PID);
            
            auto mockRecord = std::make_shared<ResourceApplicationRecord>(MOCK_UID, MOCK_PID, 1, "com.mock.bundle");
            
            PersistTime mockPersistTime(1, true, MOCK_TIME, "test", 0);
            mockRecord->resourceUnitList_.push_back(mockPersistTime);
            
            std::unordered_map<int32_t, std::shared_ptr<ResourceApplicationRecord>> mockMap;
            mockMap.emplace(MOCK_UID, mockRecord);
            bgEfficiencyResourcesMgr->GetAllEfficiencyResourcesInner(mockMap, resourceInfoList,
                MOCK_UID, MOCK_PID, false);
        }
        datas.RewindRead(0);

        // COMMAND_GET_ALL_EFFICIENCY_RESOURCES is 15 based on IDL order
        uint32_t code = 15;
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
