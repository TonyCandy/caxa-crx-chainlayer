//----------------------------------------------------------------------------
//  LayerDialog.h -- 目标图层选择对话框
//
//  注意：这里刻意用普通 CDialog，不用 CAdUiBaseDialog。
//  CAdUiBaseDialog 需要 CAXA 的 AdUi 界面环境，在 CRX 命令里创建时更容易
//  出问题（上一版右键确定后闪退，先降级到最朴素的 MFC 对话框）。
//----------------------------------------------------------------------------
#pragma once

#include <vector>

#include "resource.h"   // IDD_CXCHAIN_LAYER

class CChainLayerDialog : public CDialog
{
    DECLARE_DYNAMIC(CChainLayerDialog)

public:
    CChainLayerDialog(CWnd* pParent = NULL);

    enum { IDD = IDD_CXCHAIN_LAYER };

    void SetContext(const CString& strInfo,
                    const CString& strHint,
                    const CString& strCurrentLayer,
                    const std::vector<CString>& layers);

    CString m_strLayer;     // 目标图层（返回给调用方）
    BOOL    m_bAutoCreate;  // 图层不存在时自动创建
    BOOL    m_bStyleByLayer; // 颜色/线型/线宽随目标图层（模式 B）

protected:
    virtual void DoDataExchange(CDataExchange* pDX);
    virtual BOOL OnInitDialog();
    virtual void OnOK();

    DECLARE_MESSAGE_MAP()

private:
    CString              m_strInfo;
    CString              m_strHint;
    CString              m_strCurrentLayer;
    std::vector<CString> m_layers;
};
