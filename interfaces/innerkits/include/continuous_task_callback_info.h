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

#ifndef FOUNDATION_RESOURCESCHEDULE_BACKGROUND_TASK_MGR_INTERFACES_INNERKITS_INCLUDE_LONGTIME_TASK_EVENT_DATA_H
#define FOUNDATION_RESOURCESCHEDULE_BACKGROUND_TASK_MGR_INTERFACES_INNERKITS_INCLUDE_LONGTIME_TASK_EVENT_DATA_H

#include <cstdint>
#include <sys/types.h>
#include <string>
#include "parcel.h"

namespace OHOS {
namespace BackgroundTaskMgr {
class ContinuousTaskCallbackInfo : public Parcelable {
public:
    ContinuousTaskCallbackInfo();
    ContinuousTaskCallbackInfo(uint32_t typeId, int32_t creatorUid,
        pid_t creatorPid, std::string abilityName, bool isFromWebview = false, bool isBatchApi = false,
        const std::vector<uint32_t> &typeIds = {}, int32_t abilityId = -1, uint64_t tokenId = 0,
        bool isByRequestObject = false)
        : typeId_(typeId), creatorUid_(creatorUid), creatorPid_(creatorPid), abilityName_(abilityName),
          isFromWebview_(isFromWebview), isBatchApi_(isBatchApi), typeIds_(typeIds), abilityId_(abilityId),
          tokenId_(tokenId), isByRequestObject_(isByRequestObject) {}

    /**
     * @brief Get the id of type.
     *
     * @return The id of type.
     */
    uint32_t GetTypeId() const;

    /**
     * @brief Get the uid of notification creator.
     *
     * @return The uid of the notification creator.
     */
    int32_t GetCreatorUid() const;

    /**
     * @brief Get the pid of notification creator.
     *
     * @return The pid of the notification creator.
     */
    pid_t GetCreatorPid() const;

    /**
     * @brief Get the name of ability.
     *
     * @return The name of ability.
     */
    std::string GetAbilityName() const;

    /**
     * @brief Judge whether this ability come from webview.
     *
     * @return True if success, else false.
     */
    bool IsFromWebview() const;

    /**
     * @brief Get the id of types.
     *
     * @return The id of types.
     */
    const std::vector<uint32_t>& GetTypeIds() const;

    /**
     * @brief Get the batch api flag.
     *
     * @return The flag of batch api.
     */
    bool IsBatchApi() const;

    /**
     * @brief Get the id of ability.
     *
     * @return The id of ability.
     */
    int32_t GetAbilityId() const;

    /**
     * @brief Get the tokenId.
     *
     * @return The tokenId.
     */
    uint64_t GetTokenId() const;

    /**
     * @brief Get the continuous task id.
     *
     * @return The id.
     */
    int32_t GetContinuousTaskId() const;

    /**
     * @brief Set the continuous task id.
     *
     * @param id The continuous task id.
     */
    void SetContinuousTaskId(const int32_t id);

    /**
     * @brief Get the cancel reason.
     *
     * @return The cancel reason.
     */
    int32_t GetCancelReason() const;

    /**
     * @brief Set the cancel reasond.
     *
     * @param reason The cancel reason.
     */
    void SetCancelReason(const int32_t reason);

    /**
     * @brief Get the detailed cancel reason.
     *
     * @return The detailed cancel reason.
     */
    int32_t GetDetailedCancelReason() const;

    /**
     * @brief Set the detailed cancel reasond.
     *
     * @param reason The detailed cancel reason.
     */
    void SetDetailedCancelReason(const int32_t detailedReason);

    /**
     * @brief Get the suspend reason.
     *
     * @return The suspend reason.
     */
    int32_t GetSuspendReason() const;

    /**
     * @brief Set the suspend reason.
     *
     * @param suspendReason The suspend reason.
     */
    void SetSuspendReason(const int32_t suspendReason);

    /**
     * @brief Get the suspend state.
     *
     * @return The suspend state.
     */
    bool GetSuspendState() const;

    /**
     * @brief Set the suspend state.
     *
     * @param suspendState The suspend state.
     */
    void SetSuspendState(const bool suspendState);

    /**
     * @brief By new api 21 operation.
     *
     * @return True if success, else false.
     */
    bool IsByRequestObject() const;

    /**
     * @brief Set the operation new api.
     *
     * @param suspendState The by request operation.
     */
    void SetByRequestObject(const bool isByRequestObject);

    /**
     * @brief Get the bundle name.
     *
     * @return The bundleName.
     */
    std::string GetBundleName() const;

    /**
     * @brief Get the userId.
     *
     * @return The userId.
     */
    int32_t GetUserId() const;

    /**
     * @brief Get the app index.
     *
     * @return The appIndex.
     */
    int32_t GetAppIndex() const;

    /**
     * @brief Set the bundle name.
     *
     * @param bundleName The bundle name.
     */
    void SetBundleName(const std::string &bundleName);

    /**
     * @brief Set the userId.
     *
     * @param userId The userId.
     */
    void SetUserId(int32_t userId);

    /**
     * @brief Set the app index.
     *
     * @param appIndex The appIndex.
     */
    void SetAppIndex(int32_t appIndex);

    void SetBackgroundSubModes(const std::vector<uint32_t> &backgroundSubModes);

    void SetNotificationId(int32_t notificationId);

    void SetWantAgentBundleName(const std::string &wantAgentBundleName);

    void SetWantAgentAbilityName(const std::string &wantAgentAbilityName);

    std::vector<uint32_t> GetBackgroundSubModes() const;

    int32_t GetNotificationId() const;

    std::string GetWantAgentBundleName() const;

    std::string GetWantAgentAbilityName() const;

    void SetCancelCallBackSelf(bool cancelCallBackSelf);

    bool IsCancelCallBackSelf() const;

    bool IsStandby() const;
 
    void SetStandby(const bool isStandby);

    bool IsFromComponent() const;
 
    void SetFromComponent(const bool isFromComponent);

    void SetRenderPids(const std::vector<uint32_t> &renderPids);
    
    std::vector<uint32_t> GetRenderPids() const;

    void SetBgSubModeIds(const std::vector<uint32_t> &bgSubModeIds);

    std::vector<uint32_t> GetBgSubModeIds() const;

    /**
     * @brief Marshals a purpose into a parcel.
     *
     * @param parcel Indicates the parcel object for marshalling.
     * @return True if success, else false.
     */
    bool Marshalling(Parcel &parcel) const override;
    static ContinuousTaskCallbackInfo *Unmarshalling(Parcel &parcel);

private:
    bool ReadFromParcel(Parcel &parcel);

private:
    uint32_t typeId_ {0};
    int32_t creatorUid_ {0};
    pid_t creatorPid_ {0};
    std::string abilityName_ {""};
    bool isFromWebview_ {false};
    bool isBatchApi_ {false};
    std::vector<uint32_t> typeIds_ {};
    int32_t abilityId_ {-1};
    uint64_t tokenId_ {0};
    int32_t continuousTaskId_ {-1};
    int32_t cancelReason_ {-1};
    int32_t detailedCancelReason_ {-1};
    bool suspendState_ {false};
    int32_t suspendReason_ {-1};
    bool isByRequestObject_ {false};
    std::string bundleName_ {""};
    int32_t userId_ {0};
    int32_t appIndex_ {-1};
    std::vector<uint32_t> backgroundSubModes_ {};
    int32_t notificationId_ {-1};
    std::string wantAgentBundleName_ {""};
    std::string wantAgentAbilityName_ {""};
    bool cancelCallBackSelf_ {false};
    bool isStandby_ {false};
    bool isFromComponent_ {false};
    std::vector<uint32_t> renderPids_ {};
    std::vector<uint32_t> bgSubModeIds_ {};
};
}  // namespace BackgroundTaskMgr
}  // namespace OHOS
#endif  // FOUNDATION_RESOURCESCHEDULE_BACKGROUND_TASK_MGR_INTERFACES_INNERKITS_INCLUDE_LONGTIME_TASK_EVENT_DATA_H