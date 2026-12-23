//----------------------------------------------------------------------------
//  LayerDialog.cpp
//----------------------------------------------------------------------------
#include "StdAfx.h"
#include "LayerDialog.h"
#include "resource.h"
#include "CxTrace.h"

IMPLEMENT_DYNAMIC(CChainLayerDialog, CDialog)

// 记住上次"模式 B"的勾选状态（本会话有效）
static BOOL s_bLastStyleByLayer = TRUE;   // 默认勾选模式 B，并记住上次选择

BEGIN_MESSAGE_MAP(CChainLayerDialog, CDialog)
END_MESSAGE_MAP()

CChainLayerDialog::CChainLayerDialog(CWnd* pParent)
    : CDialog(CChainLayerDialog::IDD, pParent)
    , m_bAutoCreate(TRUE)
    , m_bStyleByLayer(s_bLastStyleByLayer)
{
}

void CChainLayerDialog::SetContext(const CString& strInfo,
                                   const CString& strHint,
                                   const CString& strCurrentLayer,
                                   const std::vector<CString>& layers)
{
    m_strInfo         = strInfo;
    m_strHint         = strHint;
    m_strCurrentLayer = strCurrentLayer;
    m_layers          = layers;
    m_strLayer        = strCurrentLayer;
}

void CChainLayerDialog::DoDataExchange(CDataExchange* pDX)
{
    CDialog::DoDataExchange(pDX);
    DDX_CBString(pDX, IDC_COMBO_LAYER, m_strLayer);
    DDX_Check(pDX, IDC_CHECK_AUTOCREATE, m_bAutoCreate);
    DDX_Check(pDX, IDC_CHECK_BYLAYER, m_bStyleByLayer);
}

BOOL CChainLayerDialog::OnInitDialog()
{
    CDialog::OnInitDialog();
    CxTrace(L"dialog: OnInitDialog enter");

    // 标题与中文界面文字在代码里设置，避免 .rc 的编码问题
    SetWindowText(_T("链选改图层"));
    SetDlgItemText(IDC_STATIC_INFO, m_strInfo);
    SetDlgItemText(IDC_STATIC_TIP,  _T("目标图层（可从列表选择，也可直接输入新名称）："));
    SetDlgItemText(IDC_STATIC_HINT, m_strHint);
    SetDlgItemText(IDC_CHECK_AUTOCREATE, _T("图层不存在时自动创建"));
    SetDlgItemText(IDC_CHECK_BYLAYER, _T("使用目标图层颜色/线型/线宽，完全融入（模式 B）"));
    SetDlgItemText(IDOK,     _T("确定"));
    SetDlgItemText(IDCANCEL, _T("取消"));

    CComboBox* pCbo = (CComboBox*)GetDlgItem(IDC_COMBO_LAYER);
    if (pCbo != NULL)
    {
        for (size_t i = 0; i < m_layers.size(); ++i)
            pCbo->AddString(m_layers[i]);

        if (!m_strLayer.IsEmpty())
            pCbo->SetWindowText(m_strLayer);
        else if (pCbo->GetCount() > 0)
            pCbo->SetCurSel(0);
    }

    CxTrace(L"dialog: OnInitDialog leave (%d layers)", (int)m_layers.size());
    return TRUE;
}

void CChainLayerDialog::OnOK()
{
    CString strName;
    GetDlgItemText(IDC_COMBO_LAYER, strName);
    strName.Trim();

    if (strName.IsEmpty())
    {
        AfxMessageBox(_T("请输入目标图层名称。"));
        return;
    }

    // 图层名与 dxf2cnc 的加工约定保持一致：不允许空白字符
    for (int i = 0; i < strName.GetLength(); ++i)
    {
        const TCHAR ch = strName[i];
        if (ch == _T(' ') || ch == _T('\t'))
        {
            AfxMessageBox(_T("图层名不能包含空格或制表符。"));
            return;
        }
    }

    m_strLayer = strName;
    s_bLastStyleByLayer = m_bStyleByLayer;   // 记住本次选择
    CDialog::OnOK();
}
