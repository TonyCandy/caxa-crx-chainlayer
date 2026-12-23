//----------------------------------------------------------------------------
//  LayerUtil.cpp
//
//  只使用官方层表接口（getLayerTable / newIterator / getRecord / getName /
//  has / add / setName），不直接改数据库底层，不改图层的颜色、线型等全局样式。
//----------------------------------------------------------------------------
#include "StdAfx.h"
#include "LayerUtil.h"
#include "CxTrace.h"

#include <algorithm>
#include <string.h>
#include <stdlib.h>

// 注意：crxutmem.h 的 include guard 是错的（#ifndef _CRXUTMEM_H 却 #define _CRXCUTMEM_H），
// 每个编译单元只能包含一次 —— 已在 StdAfx.h 里统一包含，此处不得再包含。

namespace
{

CRxDbDatabase* CurrentDb()
{
    return crxdbHostApplicationServices()->workingDatabase();
}

} // namespace

namespace LayerUtil
{

void CollectNames(std::vector<CString>& names)
{
    names.clear();

    CRxDbDatabase* pDb = CurrentDb();
    if (pDb == NULL)
        return;

    CRxDbLayerTable* pLayerTbl = NULL;
    pDb->getLayerTable(pLayerTbl, CRxDb::kForRead);
    if (pLayerTbl == NULL)
        return;

    CRxDbLayerTableIterator* pItr = NULL;
    pLayerTbl->newIterator(pItr);
    if (pItr != NULL)
    {
        for (; !pItr->done(); pItr->step())
        {
            CRxDbLayerTableRecord* pRec = NULL;
            pItr->getRecord(pRec, CRxDb::kForRead);
            if (pRec == NULL)
                continue;

            CxCHAR* pName = NULL;
            pRec->getName(pName);
            if (pName != NULL && pName[0] != 0)
            {
                names.push_back(CString(pName));
                ::crxutDelString(pName);   // 用 SDK 的释放接口，不用 free()
            }
            else if (pName != NULL)
            {
                ::crxutDelString(pName);
            }
            pRec->close();
        }
        delete pItr;
    }

    pLayerTbl->close();

    std::sort(names.begin(), names.end());
}

bool Exists(const CxCHAR* pszName)
{
    if (pszName == NULL || pszName[0] == 0)
        return false;

    CRxDbDatabase* pDb = CurrentDb();
    if (pDb == NULL)
        return false;

    CRxDbLayerTable* pLayerTbl = NULL;
    pDb->getLayerTable(pLayerTbl, CRxDb::kForRead);
    if (pLayerTbl == NULL)
        return false;

    const bool bHas = pLayerTbl->has(pszName);
    pLayerTbl->close();
    return bHas;
}

bool Ensure(const CxCHAR* pszName, CString& error)
{
    error.Empty();

    if (pszName == NULL || pszName[0] == 0)
    {
        error = _T("图层名为空。");
        return false;
    }

    CRxDbDatabase* pDb = CurrentDb();
    if (pDb == NULL)
    {
        error = _T("无法获取当前图形数据库。");
        return false;
    }

    CRxDbLayerTable* pLayerTbl = NULL;
    pDb->getLayerTable(pLayerTbl, CRxDb::kForWrite);
    if (pLayerTbl == NULL)
    {
        error = _T("无法以写方式打开图层表（图形可能为只读）。");
        return false;
    }

    if (pLayerTbl->has(pszName))
    {
        pLayerTbl->close();
        return true;
    }

    CRxDbLayerTableRecord* pRec = new CRxDbLayerTableRecord();
    pRec->setName(pszName);

    CRxDbObjectId recId;
    pLayerTbl->add(recId, pRec);
    pRec->close();
    pLayerTbl->close();

    if (!Exists(pszName))
    {
        error = _T("创建图层失败（可能没有写权限）。");
        return false;
    }
    return true;
}

CString LayerOf(const CRxDbObjectId& id)
{
    CString sName;

    CRxDbEntity* pEnt = NULL;
    crxdbOpenObject(pEnt, id, CRxDb::kForRead, false);
    if (pEnt == NULL)
        return sName;

    const CxCHAR* pszLayer = pEnt->layer();
    if (pszLayer != NULL)
        sName = pszLayer;

    pEnt->close();
    return sName;
}

bool IsLockedOrFrozen(const CxCHAR* pszName, CString& reason)
{
    reason.Empty();

    if (pszName == NULL || pszName[0] == 0)
        return false;

    CRxDbDatabase* pDb = CurrentDb();
    if (pDb == NULL)
        return false;

    CRxDbLayerTable* pLayerTbl = NULL;
    pDb->getLayerTable(pLayerTbl, CRxDb::kForRead);
    if (pLayerTbl == NULL)
        return false;

    bool bFound = false;

    CRxDbLayerTableIterator* pItr = NULL;
    pLayerTbl->newIterator(pItr);
    if (pItr != NULL)
    {
        for (; !pItr->done(); pItr->step())
        {
            CRxDbLayerTableRecord* pRec = NULL;
            pItr->getRecord(pRec, CRxDb::kForRead);
            if (pRec == NULL)
                continue;

            CxCHAR* pName = NULL;
            pRec->getName(pName);
            if (pName != NULL)
            {
                const bool bSame = (wcscmp(pName, pszName) == 0);
                ::crxutDelString(pName);   // 用 SDK 的释放接口，不用 free()

                if (bSame)
                {
                    bFound = true;

                    CString strFlags;
                    if (pRec->isLocked())
                        strFlags = _T("已锁定");
                    if (pRec->isFrozen())
                        strFlags += strFlags.IsEmpty() ? CString(_T("已冻结")) : CString(_T("、已冻结"));
                    reason = strFlags;
                }
            }
            pRec->close();

            if (bFound)
                break;
        }
        delete pItr;
    }

    pLayerTbl->close();
    return bFound && !reason.IsEmpty();
}

} // namespace LayerUtil
