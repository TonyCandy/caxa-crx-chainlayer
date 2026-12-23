//----------------------------------------------------------------------------
//  LayerUtil.h -- 图层表读写（只做"查名字 / 建名字"，不改图层全局样式）
//----------------------------------------------------------------------------
#pragma once

#include <vector>

namespace LayerUtil
{

// 当前图形全部图层名（升序）
void CollectNames(std::vector<CString>& names);

// 图层是否存在
bool Exists(const CxCHAR* pszName);

// 不存在则创建；成功返回 true，失败时 error 带原因
bool Ensure(const CxCHAR* pszName, CString& error);

// 图元当前所在图层名（失败返回空串）
CString LayerOf(const CRxDbObjectId& id);

// 目标图层是否锁定/冻结，返回 true 并给出原因（用于提示，不阻止操作）
bool IsLockedOrFrozen(const CxCHAR* pszName, CString& reason);

} // namespace LayerUtil
