#pragma once
#include <stdint.h>
#include <stdbool.h>

//typedef enum {
//    USBD_OK   = 0,
//    USBD_BUSY = 1,
//    USBD_FAIL = 2,
//} USBD_StatusTypeDef;
//
///* Стандартный SETUP-пакет в формате ST */
//typedef struct {
//    uint8_t  bmRequest;
//    uint8_t  bRequest;
//    uint16_t wValue;
//    uint16_t wIndex;
//    uint16_t wLength;
//} USBD_SetupReqTypedef;

struct _USBD_HandleTypeDef;

/* Таблица коллбэков USB-класса (1-в-1 как USBD_ClassTypeDef в STM32) */
//typedef struct {
//    uint8_t (*Init)            (struct _USBD_HandleTypeDef *pdev, uint8_t cfgidx);
//    uint8_t (*DeInit)          (struct _USBD_HandleTypeDef *pdev, uint8_t cfgidx);
//    /* Control Endpoints */
//    uint8_t (*Setup)           (struct _USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req);
//    uint8_t (*EP0_TxSent)      (struct _USBD_HandleTypeDef *pdev);
//    uint8_t (*EP0_RxReady)     (struct _USBD_HandleTypeDef *pdev);
//    /* Class Specific Endpoints (EP1..EP5) */
//    uint8_t (*DataIn)          (struct _USBD_HandleTypeDef *pdev, uint8_t epnum);
//    uint8_t (*DataOut)         (struct _USBD_HandleTypeDef *pdev, uint8_t epnum);
//    uint8_t (*SOF)             (struct _USBD_HandleTypeDef *pdev);
//    uint8_t (*IsoINIncomplete) (struct _USBD_HandleTypeDef *pdev, uint8_t epnum);
//    uint8_t (*IsoOUTIncomplete)(struct _USBD_HandleTypeDef *pdev, uint8_t epnum);
//} USBD_ClassTypeDef;

//typedef struct _USBD_HandleTypeDef {
//    uint8_t            dev_config;
//    uint8_t            dev_speed;     // 0 = High-Speed, 1 = Full-Speed (как USBD_SPEED_HIGH / FULL)
//    uint8_t            dev_state;
//    USBD_ClassTypeDef *pClass;
//    void              *pClassData;
//    void              *pUserData;
//} USBD_HandleTypeDef;

/* --- Низкоуровневое API (аналог USBD_LL_* и USBD_Ctl* в ST) --- */
void               USBD_RegisterClass(USBD_HandleTypeDef *pdev, USBD_ClassTypeDef *pclass);

/* Управление конечными точками */
USBD_StatusTypeDef USBD_LL_OpenEP(USBD_HandleTypeDef *pdev, uint8_t ep_addr, uint8_t ep_type, uint16_t ep_mps);
USBD_StatusTypeDef USBD_LL_CloseEP(USBD_HandleTypeDef *pdev, uint8_t ep_addr);
USBD_StatusTypeDef USBD_LL_FlushEP(USBD_HandleTypeDef *pdev, uint8_t ep_addr);
USBD_StatusTypeDef USBD_LL_StallEP(USBD_HandleTypeDef *pdev, uint8_t ep_addr);
USBD_StatusTypeDef USBD_LL_ClearStallEP(USBD_HandleTypeDef *pdev, uint8_t ep_addr);

/* Передача и приём данных по EP1..EP5 (DataIn / DataOut вызываются по завершении!) */
USBD_StatusTypeDef USBD_LL_Transmit(USBD_HandleTypeDef *pdev, uint8_t ep_addr, const uint8_t *pbuf, uint32_t size);
USBD_StatusTypeDef USBD_LL_PrepareReceive(USBD_HandleTypeDef *pdev, uint8_t ep_addr, uint8_t *pbuf, uint32_t size);
uint32_t           USBD_LL_GetRxDataSize(USBD_HandleTypeDef *pdev, uint8_t ep_addr);

/* Управление передачей/приёмом по EP0 (EP0_TxSent / EP0_RxReady вызываются по завершении!) */
USBD_StatusTypeDef USBD_CtlSendData(USBD_HandleTypeDef *pdev, const uint8_t *pbuf, uint16_t len);
USBD_StatusTypeDef USBD_CtlPrepareRx(USBD_HandleTypeDef *pdev, uint8_t *pbuf, uint16_t len);
USBD_StatusTypeDef USBD_CtlSendStatus(USBD_HandleTypeDef *pdev);
void               USBD_CtlError(USBD_HandleTypeDef *pdev, USBD_SetupReqTypedef *req);
