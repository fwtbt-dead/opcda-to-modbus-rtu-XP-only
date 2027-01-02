// Pure main-window layout geometry for the rc5 responsive GUI.
// Kept free of Win32 calls so the same math can be unit-tested offline and
// is used verbatim by LayoutMainWindow() in src/gui.cpp.
#ifndef UI_LAYOUT_H
#define UI_LAYOUT_H

enum UiLabelIndex {
    UI_LBL_OPC = 0,
    UI_LBL_COM,
    UI_LBL_BAUD,
    UI_LBL_DATA,
    UI_LBL_STOP,
    UI_LBL_PARITY,
    UI_LBL_SLAVE,
    UI_LBL_POLL,
    UI_LBL_TAGS,
    UI_LBL_SERVICE,
    UI_LBL_COUNT
};

enum UiButtonIndex {
    UI_BTN_LIST = 0,
    UI_BTN_BROWSE,
    UI_BTN_MONITOR,
    UI_BTN_AREA,
    UI_BTN_TEST,
    UI_BTN_ADD,
    UI_BTN_EDIT,
    UI_BTN_REMOVE,
    UI_BTN_LOAD,
    UI_BTN_EXPORT,
    UI_BTN_SAVE,
    UI_BTN_INSTALL,
    UI_BTN_START,
    UI_BTN_STOP,
    UI_BTN_STATUS,
    UI_BTN_UNINSTALL,
    UI_BTN_COUNT
};

struct UiLayoutMetrics {
    int lineH;
    int editH;
    int btnH;
    int gap;
    int margin;
    int logH;
    int counterH;
    int padX;
};

struct UiRect {
    int x;
    int y;
    int w;
    int h;
};

struct UiMainLayout {
    UiRect opcLabel;
    UiRect opcCombo;
    UiRect listServersBtn;
    UiRect browseTagsBtn;
    UiRect monitorBtn;
    UiRect areaMapBtn;

    UiRect comLabel;
    UiRect comCombo;
    UiRect baudLabel;
    UiRect baudEdit;
    UiRect dataLabel;
    UiRect dataEdit;
    UiRect stopLabel;
    UiRect stopEdit;
    UiRect parityLabel;
    UiRect parityCombo;

    UiRect slaveLabel;
    UiRect slaveEdit;
    UiRect pollLabel;
    UiRect pollEdit;
    UiRect testConnBtn;

    UiRect tagsLabel;
    UiRect tagList;

    UiRect addBtn;
    UiRect editBtn;
    UiRect removeBtn;
    UiRect loadBtn;
    UiRect exportBtn;
    UiRect saveBtn;

    UiRect serviceLabel;
    UiRect installBtn;
    UiRect startBtn;
    UiRect stopBtn;
    UiRect statusBtn;
    UiRect uninstallBtn;

    UiRect logEdit;
    UiRect counter;
};

inline int UiMinOpcComboWidth() { return 120; }
inline int UiMinContentWidth() { return 40; }
inline int UiMinListHeight(const UiLayoutMetrics& m) {
    int h = m.lineH * 6;
    return h < 80 ? 80 : h;
}

inline int UiListTop(const UiLayoutMetrics& m) {
    return m.margin + m.btnH + m.gap + m.editH + m.gap + m.btnH + m.gap +
           m.lineH + m.gap + m.lineH + m.gap;
}

inline int UiBottomFixedHeight(const UiLayoutMetrics& m) {
    return m.gap + m.btnH + m.gap + m.btnH + m.gap + m.logH + m.gap +
           m.counterH + m.margin;
}

inline void ComputeMinClientSize(const UiLayoutMetrics& m,
                                 const int labelW[UI_LBL_COUNT],
                                 const int btnW[UI_BTN_COUNT],
                                 int& minW, int& minH) {
    int rowOpc = 2 * m.margin + labelW[UI_LBL_OPC] + UiMinOpcComboWidth() +
                 btnW[UI_BTN_LIST] + btnW[UI_BTN_BROWSE] + btnW[UI_BTN_MONITOR] +
                 btnW[UI_BTN_AREA] + 5 * m.gap;
    int rowCom = 2 * m.margin + labelW[UI_LBL_COM] + 80 + labelW[UI_LBL_BAUD] +
                 60 + labelW[UI_LBL_DATA] + 40 + labelW[UI_LBL_STOP] + 40 +
                 labelW[UI_LBL_PARITY] + 60 + 9 * m.gap;
    int rowSlave = 2 * m.margin + labelW[UI_LBL_SLAVE] + 50 +
                   labelW[UI_LBL_POLL] + 80 + btnW[UI_BTN_TEST] + 4 * m.gap;
    int rowTags = 2 * m.margin + btnW[UI_BTN_ADD] + btnW[UI_BTN_EDIT] +
                  btnW[UI_BTN_REMOVE] + btnW[UI_BTN_LOAD] + btnW[UI_BTN_EXPORT] +
                  btnW[UI_BTN_SAVE] + 5 * m.gap;
    int rowService = 2 * m.margin + labelW[UI_LBL_SERVICE] + btnW[UI_BTN_INSTALL] +
                     btnW[UI_BTN_START] + btnW[UI_BTN_STOP] + btnW[UI_BTN_STATUS] +
                     btnW[UI_BTN_UNINSTALL] + 5 * m.gap;

    minW = rowOpc;
    if (rowCom > minW) minW = rowCom;
    if (rowSlave > minW) minW = rowSlave;
    if (rowTags > minW) minW = rowTags;
    if (rowService > minW) minW = rowService;
    if (minW < 640) minW = 640;

    minH = UiListTop(m) + UiMinListHeight(m) + UiBottomFixedHeight(m);
}

inline void ComputeMainLayout(const UiLayoutMetrics& m, int cw, int ch,
                              const int labelW[UI_LBL_COUNT],
                              const int btnW[UI_BTN_COUNT],
                              UiMainLayout& o) {
    const int gap = m.gap;
    const int margin = m.margin;
    const int labelH = m.lineH;

    // Zone 1: fixed-height top connection/buttons panel. Only the OPC ProgID
    // combobox stretches horizontally; buttons keep fixed font-based widths
    // anchored to the right edge.
    int rowAy = margin;
    int opcLabelY = rowAy + (m.btnH - labelH) / 2;
    int buttonsBlockW = btnW[UI_BTN_LIST] + btnW[UI_BTN_BROWSE] +
                        btnW[UI_BTN_MONITOR] + btnW[UI_BTN_AREA] + 3 * gap;
    int topRight = cw - margin;
    int opcComboX = margin + labelW[UI_LBL_OPC] + gap;
    int opcComboW = (topRight - buttonsBlockW - gap) - opcComboX;
    if (opcComboW < UiMinOpcComboWidth()) opcComboW = UiMinOpcComboWidth();
    int bx = topRight - buttonsBlockW;

    o.opcLabel.x = margin; o.opcLabel.y = opcLabelY;
    o.opcLabel.w = labelW[UI_LBL_OPC]; o.opcLabel.h = labelH;
    o.opcCombo.x = opcComboX; o.opcCombo.y = rowAy;
    o.opcCombo.w = opcComboW; o.opcCombo.h = 240;
    o.listServersBtn.x = bx; o.listServersBtn.y = rowAy;
    o.listServersBtn.w = btnW[UI_BTN_LIST]; o.listServersBtn.h = m.btnH;
    bx += btnW[UI_BTN_LIST] + gap;
    o.browseTagsBtn.x = bx; o.browseTagsBtn.y = rowAy;
    o.browseTagsBtn.w = btnW[UI_BTN_BROWSE]; o.browseTagsBtn.h = m.btnH;
    bx += btnW[UI_BTN_BROWSE] + gap;
    o.monitorBtn.x = bx; o.monitorBtn.y = rowAy;
    o.monitorBtn.w = btnW[UI_BTN_MONITOR]; o.monitorBtn.h = m.btnH;
    bx += btnW[UI_BTN_MONITOR] + gap;
    o.areaMapBtn.x = bx; o.areaMapBtn.y = rowAy;
    o.areaMapBtn.w = btnW[UI_BTN_AREA]; o.areaMapBtn.h = m.btnH;

    int rowBy = rowAy + m.btnH + gap;
    int rowBLabelY = rowBy + (m.editH - labelH) / 2;
    int x = margin;
    o.comLabel.x = x; o.comLabel.y = rowBLabelY;
    o.comLabel.w = labelW[UI_LBL_COM]; o.comLabel.h = labelH;
    x += labelW[UI_LBL_COM] + gap;
    o.comCombo.x = x; o.comCombo.y = rowBy; o.comCombo.w = 80; o.comCombo.h = 200;
    x += 80 + gap;
    o.baudLabel.x = x; o.baudLabel.y = rowBLabelY;
    o.baudLabel.w = labelW[UI_LBL_BAUD]; o.baudLabel.h = labelH;
    x += labelW[UI_LBL_BAUD] + gap;
    o.baudEdit.x = x; o.baudEdit.y = rowBy; o.baudEdit.w = 60; o.baudEdit.h = m.editH;
    x += 60 + gap;
    o.dataLabel.x = x; o.dataLabel.y = rowBLabelY;
    o.dataLabel.w = labelW[UI_LBL_DATA]; o.dataLabel.h = labelH;
    x += labelW[UI_LBL_DATA] + gap;
    o.dataEdit.x = x; o.dataEdit.y = rowBy; o.dataEdit.w = 40; o.dataEdit.h = m.editH;
    x += 40 + gap;
    o.stopLabel.x = x; o.stopLabel.y = rowBLabelY;
    o.stopLabel.w = labelW[UI_LBL_STOP]; o.stopLabel.h = labelH;
    x += labelW[UI_LBL_STOP] + gap;
    o.stopEdit.x = x; o.stopEdit.y = rowBy; o.stopEdit.w = 40; o.stopEdit.h = m.editH;
    x += 40 + gap;
    o.parityLabel.x = x; o.parityLabel.y = rowBLabelY;
    o.parityLabel.w = labelW[UI_LBL_PARITY]; o.parityLabel.h = labelH;
    x += labelW[UI_LBL_PARITY] + gap;
    o.parityCombo.x = x; o.parityCombo.y = rowBy; o.parityCombo.w = 60; o.parityCombo.h = 120;

    int rowCy = rowBy + m.editH + gap;
    int rowCLabelY = rowCy + (m.btnH - labelH) / 2;
    int rowCEditY = rowCy + (m.btnH - m.editH) / 2;
    if (rowCEditY < rowCy) rowCEditY = rowCy;
    x = margin;
    o.slaveLabel.x = x; o.slaveLabel.y = rowCLabelY;
    o.slaveLabel.w = labelW[UI_LBL_SLAVE]; o.slaveLabel.h = labelH;
    x += labelW[UI_LBL_SLAVE] + gap;
    o.slaveEdit.x = x; o.slaveEdit.y = rowCEditY; o.slaveEdit.w = 50; o.slaveEdit.h = m.editH;
    x += 50 + gap;
    o.pollLabel.x = x; o.pollLabel.y = rowCLabelY;
    o.pollLabel.w = labelW[UI_LBL_POLL]; o.pollLabel.h = labelH;
    x += labelW[UI_LBL_POLL] + gap;
    o.pollEdit.x = x; o.pollEdit.y = rowCEditY; o.pollEdit.w = 80; o.pollEdit.h = m.editH;
    x += 80 + gap;
    o.testConnBtn.x = x; o.testConnBtn.y = rowCy;
    o.testConnBtn.w = btnW[UI_BTN_TEST]; o.testConnBtn.h = m.btnH;

    // Zone 2: tag label + ListView; the ListView absorbs all extra height.
    int tagsLabelY = rowCy + m.btnH + gap;
    o.tagsLabel.x = margin; o.tagsLabel.y = tagsLabelY;
    o.tagsLabel.w = labelW[UI_LBL_TAGS]; o.tagsLabel.h = labelH;
    int listTop = tagsLabelY + labelH + gap;
    int contentW = cw - 2 * margin;
    if (contentW < UiMinContentWidth()) contentW = UiMinContentWidth();

    // Zones 3 + 4: table buttons, service buttons, log and counter are
    // fixed-height blocks anchored to the bottom edge.
    int counterY = ch - margin - m.counterH;
    int logY = counterY - gap - m.logH;
    int serviceY = logY - gap - m.btnH;
    int tagBtnY = serviceY - gap - m.btnH;
    int listBottom = tagBtnY - gap;
    int listH = listBottom - listTop;
    if (listH < 1) listH = 1;

    o.tagList.x = margin; o.tagList.y = listTop;
    o.tagList.w = contentW; o.tagList.h = listH;

    x = margin;
    o.addBtn.x = x; o.addBtn.y = tagBtnY; o.addBtn.w = btnW[UI_BTN_ADD]; o.addBtn.h = m.btnH;
    x += btnW[UI_BTN_ADD] + gap;
    o.editBtn.x = x; o.editBtn.y = tagBtnY; o.editBtn.w = btnW[UI_BTN_EDIT]; o.editBtn.h = m.btnH;
    x += btnW[UI_BTN_EDIT] + gap;
    o.removeBtn.x = x; o.removeBtn.y = tagBtnY; o.removeBtn.w = btnW[UI_BTN_REMOVE]; o.removeBtn.h = m.btnH;
    x += btnW[UI_BTN_REMOVE] + gap;
    o.loadBtn.x = x; o.loadBtn.y = tagBtnY; o.loadBtn.w = btnW[UI_BTN_LOAD]; o.loadBtn.h = m.btnH;
    x += btnW[UI_BTN_LOAD] + gap;
    o.exportBtn.x = x; o.exportBtn.y = tagBtnY; o.exportBtn.w = btnW[UI_BTN_EXPORT]; o.exportBtn.h = m.btnH;
    x += btnW[UI_BTN_EXPORT] + gap;
    o.saveBtn.x = x; o.saveBtn.y = tagBtnY; o.saveBtn.w = btnW[UI_BTN_SAVE]; o.saveBtn.h = m.btnH;

    int svcLabelY = serviceY + (m.btnH - labelH) / 2;
    o.serviceLabel.x = margin; o.serviceLabel.y = svcLabelY;
    o.serviceLabel.w = labelW[UI_LBL_SERVICE]; o.serviceLabel.h = labelH;
    x = margin + labelW[UI_LBL_SERVICE] + gap;
    o.installBtn.x = x; o.installBtn.y = serviceY; o.installBtn.w = btnW[UI_BTN_INSTALL]; o.installBtn.h = m.btnH;
    x += btnW[UI_BTN_INSTALL] + gap;
    o.startBtn.x = x; o.startBtn.y = serviceY; o.startBtn.w = btnW[UI_BTN_START]; o.startBtn.h = m.btnH;
    x += btnW[UI_BTN_START] + gap;
    o.stopBtn.x = x; o.stopBtn.y = serviceY; o.stopBtn.w = btnW[UI_BTN_STOP]; o.stopBtn.h = m.btnH;
    x += btnW[UI_BTN_STOP] + gap;
    o.statusBtn.x = x; o.statusBtn.y = serviceY; o.statusBtn.w = btnW[UI_BTN_STATUS]; o.statusBtn.h = m.btnH;
    x += btnW[UI_BTN_STATUS] + gap;
    o.uninstallBtn.x = x; o.uninstallBtn.y = serviceY; o.uninstallBtn.w = btnW[UI_BTN_UNINSTALL]; o.uninstallBtn.h = m.btnH;

    o.logEdit.x = margin; o.logEdit.y = logY; o.logEdit.w = contentW; o.logEdit.h = m.logH;
    o.counter.x = margin; o.counter.y = counterY; o.counter.w = contentW; o.counter.h = m.counterH;
}

#endif
