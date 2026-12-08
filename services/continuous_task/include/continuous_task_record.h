/*
 * Copyright (c) 2022-2026 Huawei Device Co., Ltd.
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

#ifndef FOUNDATION_RESOURCESCHEDULE_BACKGROUND_TASK_MGR_SERVICES_CONTINUOUS_TASK_INCLUDE_CONTINUOUS_TASK_INFO_H
#define FOUNDATION_RESOURCESCHEDULE_BACKGROUND_TASK_MGR_SERVICES_CONTINUOUS_TASK_INCLUDE_CONTINUOUS_TASK_INFO_H

#include "iremote_object.h"
#include "nlohmann/json.hpp"
#include "parcel.h"
#include "want_agent.h"
#include "progress_info.h"

namespace OHOS {
namespace BackgroundTaskMgr {

// stop task reason
enum : int32_t {
    USER_CANCEL,
    REMOVE_NOTIFICATION_CANCEL,
    FREEZE_CANCEL,
    SYSTEM_CANCEL,
};

struct WantAgentInfo {
    std::string bundleName_ {""};
    std::string abilityName_ {""};
};

class ContinuousTaskRecord {
public:
    ContinuousTaskRecord() = default;
    ContinuousTaskRecord(const std::string &bundleName, const std::string &abilityName,
         int32_t uid, int32_t pid, uint32_t bgModeId, bool isBatchApi = false,
         const std::vector<uint32_t> &bgModeIds = {}, int32_t abilityId = -1);
    std::string GetBundleName() const;
    std::string GetAbilityName() const;
    bool IsNewApi() const;
    bool IsFromWebview() const;
    uint32_t GetBgModeId() const;
    int32_t GetUserId() const;
    int32_t GetUid() const;
    pid_t GetPid() const;
    int32_t GetAbilityId() const;
    std::string GetNotificationLabel() const;
    int32_t GetNotificationId() const;
    int32_t GetContinuousTaskId() const;
    std::shared_ptr<AbilityRuntime::WantAgent::WantAgent> GetWantAgent() const;
    std::string ParseToJsonStr();
    bool ParseFromJson(const nlohmann::json &value);
    std::string ToString(std::vector<uint32_t> &bgmodes);
    bool IsSystem() const;
    int32_t GetSuspendAudioTaskTimes() const;
    std::string GetSubNotificationLabel() const;
    int32_t GetSubNotificationId() const;
    int32_t GetAppIndex() const;
    std::shared_ptr<ProgressInfo> GetProgressInfo() const;
    bool NeedNotificationForInnerApi() const;
    bool IsFromComponent() const;
    void ResetModeDataTransfer();
    void RemoveModeDataTransfer(const std::vector<uint32_t> &modes, const std::vector<uint32_t> &subModes);
    void RecoverTaskMode(const std::vector<uint32_t> &modes, const std::vector<uint32_t> &subModes, uint32_t bgModeId);
    void SetRenderPids(const std::vector<uint32_t> &renderPids);
    std::vector<uint32_t> GetRenderPids() const;

private:
    std::vector<uint32_t> ToVector(std::string &str);
    void SetRecordValue(const nlohmann::json &value);
    void ParseProgressInfo(const nlohmann::json &value);

    std::string bundleName_ {""};
    std::string abilityName_ {""};
    std::shared_ptr<AbilityRuntime::WantAgent::WantAgent> wantAgent_ {nullptr};
    int32_t userId_ {0};
    int32_t uid_ {0};
    pid_t pid_ {0};
    uint32_t bgModeId_ {0};
    bool isNewApi_ {false};
    // 标记是否通过内部API申请的长时任务
    bool isFromWebview_ {false};
    // 标记通过SA申请长时任务是否需要发送通知
    bool needNotificationForInnerApi_ {false};
    std::string notificationLabel_ {""};
    int32_t notificationId_ {-1};
    std::string subNotificationLabel_ {""};
    int32_t subNotificationId_ {-1};
    std::shared_ptr<WantAgentInfo> wantAgentInfo_ {nullptr};
    std::string appName_ {""};
    uint64_t fullTokenId_ {0};
    uint64_t callingTokenId_ {0};
    bool isBatchApi_ {false};
    std::vector<uint32_t> bgModeIds_ {};
    std::vector<uint32_t> bgSubModeIds_ {};
    int32_t abilityId_ {-1};
    int32_t reason_ {0};
    int32_t detailedCancelReason_ {0};
    bool isSystem_ {false};
    int32_t continuousTaskId_ {-1};
    bool suspendState_ {false};
    int32_t suspendReason_ {0};
    int32_t suspendAudioTaskTimes_ {0};
    bool isCombinedTaskNotification_ {false};
    int32_t combinedNotificationTaskId_ {-1};
    bool isByRequestObject_ {false};
    int32_t appIndex_ {-1};
    bool audioDetectFail_ {false};
    bool audioPlayState_ {true};
    bool isStandby_ {false};
    bool isStandbySuspend_ {false};
    std::shared_ptr<ProgressInfo> progressInfo_ {nullptr};
    // 标记是否通过组件申请的长时任务
    bool isFromComponent_ {false};
    bool isByStartContinuousTask_ {false};
    std::vector<uint32_t> renderPids_ {};
    // 任务更新时新增的后台任务类型，仅用于大数据打点，不持久化
    uint32_t addBgModes_ {0};

    friend class BgContinuousTaskMgr;
    friend class NotificationTools;
};
}  // namespace BackgroundTaskMgr
}  // namespace OHOS
#endif  // FOUNDATION_RESOURCESCHEDULE_BACKGROUND_TASK_MGR_SERVICES_CONTINUOUS_TASK_INCLUDE_CONTINUOUS_TASK_INFO_H