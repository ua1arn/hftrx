#ifndef MUSB_MTP_H_
#define MUSB_MTP_H_

#include <stdint.h>
#include <stdbool.h>
#include "musb_dev.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MTP_CONT_HEADER_SIZE            12U
#define MTP_MEDIA_PACKET                512U
#define MTP_NOTIFY_PACKET_SIZE          28U
#define MTP_TX_BUF_SIZE                 2048U
#define MTP_RX_BUF_SIZE                 1024U
#define MTP_MAX_FILE_NAME               255U
#define MTP_MAX_OBJECT_HANDLES          100U

#ifndef MTP_STORAGE_ID
#define MTP_STORAGE_ID                  0x00010001U
#endif

/* MTP class-specific EP0 requests */
#define MTP_REQ_CANCEL                  0x64U
#define MTP_REQ_GET_EXT_EVENT_DATA      0x65U
#define MTP_REQ_RESET                   0x66U
#define MTP_REQ_GET_DEVICE_STATUS       0x67U

/* Container types */
#define MTP_CONT_TYPE_UNDEFINED         0U
#define MTP_CONT_TYPE_COMMAND           1U
#define MTP_CONT_TYPE_DATA              2U
#define MTP_CONT_TYPE_RESPONSE          3U
#define MTP_CONT_TYPE_EVENT             4U

/* Response codes */
#define MTP_RESPONSE_OK                                     0x2001U
#define MTP_RESPONSE_GENERAL_ERROR                          0x2002U
#define MTP_RESPONSE_OPERATION_NOT_SUPPORTED                0x2005U
#define MTP_RESPONSE_PARAMETER_NOT_SUPPORTED                0x2006U
#define MTP_RESPONSE_INCOMPLETE_TRANSFER                    0x2007U
#define MTP_RESPONSE_INVALID_STORAGE_ID                     0x2008U
#define MTP_RESPONSE_INVALID_OBJECT_HANDLE                  0x2009U
#define MTP_RESPONSE_DEVICEPROP_NOT_SUPPORTED               0x200AU
#define MTP_RESPONSE_STORE_FULL                             0x200CU
#define MTP_RESPONSE_ACCESS_DENIED                          0x200FU
#define MTP_RESPONSE_STORE_NOT_AVAILABLE                    0x2013U
#define MTP_RESPONSE_SPECIFICATION_BY_FORMAT_NOT_SUPPORTED  0x2014U
#define MTP_RESPONSE_NO_VALID_OBJECT_INFO                   0x2015U
#define MTP_RESPONSE_DEVICE_BUSY                            0x2019U
#define MTP_RESPONSE_INVALID_PARENT_OBJECT                  0x201AU
#define MTP_RESPONSE_INVALID_PARAMETER                      0x201DU
#define MTP_RESPONSE_SESSION_ALREADY_OPEN                   0x201EU
#define MTP_RESPONSE_TRANSACTION_CANCELLED                  0x201FU
#define MTP_RESPONSE_SESSION_NOT_OPEN                       0x2003U
#define MTP_RESPONSE_OBJECT_PROP_NOT_SUPPORTED              0xA80AU

/* Object formats */
#define MTP_OBJ_FORMAT_UNDEFINED        0x3000U
#define MTP_OBJ_FORMAT_ASSOCIATION      0x3001U
#define MTP_OBJ_FORMAT_TEXT             0x3004U
#define MTP_OBJ_FORMAT_EXECUTABLE       0x3003U
#define MTP_OBJ_FORMAT_WAV              0x3008U
#define MTP_OBJ_FORMAT_MP3              0x3009U
#define MTP_OBJ_FORMAT_EXIF_JPEG        0x3801U
#define MTP_OBJ_FORMAT_BMP              0x3804U
#define MTP_OBJ_FORMAT_PNG              0x380BU

/* Event codes */
#define MTP_EVENT_CANCELTRANSACTION     0x4001U
#define MTP_EVENT_OBJECTADDED           0x4002U
#define MTP_EVENT_OBJECTREMOVED         0x4003U
#define MTP_EVENT_STOREADDED            0x4004U
#define MTP_EVENT_STOREREMOVED          0x4005U

typedef struct {
    uint32_t temp_length;
    uint32_t prv_len;
    uint32_t totallen;
    uint32_t rx_length;
    uint32_t readbytes;
} MTP_DataLengthTypeDef;

typedef struct __attribute__((packed)) {
    uint32_t Storage_id;
    uint16_t ObjectFormat;
    uint16_t ProtectionStatus;
    uint32_t ObjectCompressedSize;
    uint16_t ThumbFormat;
    uint32_t ThumbCompressedSize;
    uint32_t ThumbPixWidth;
    uint32_t ThumbPixHeight;
    uint32_t ImagePixWidth;
    uint32_t ImagePixHeight;
    uint32_t ImageBitDepth;
    uint32_t ParentObject;
    uint16_t AssociationType;
    uint32_t AssociationDesc;
    uint32_t SequenceNumber;
    uint8_t  Filename_len;
    uint16_t Filename[MTP_MAX_FILE_NAME];
    uint32_t CaptureDate;
    uint32_t ModificationDate;
    uint8_t  Keywords;
} MTP_ObjectInfoTypeDef;

/* Колбэки уровня хранилища / ФС (совместимы по смыслу с USBD_MTP_ItfTypeDef) */
typedef struct {
    uint8_t  (*Init)(void);
    uint8_t  (*DeInit)(void);
    uint32_t (*ReadData)(uint32_t handle, uint8_t *buff, MTP_DataLengthTypeDef *data_length);
    uint16_t (*Create_NewObject)(const MTP_ObjectInfoTypeDef *info, uint32_t parent_handle);
    uint32_t (*GetIdx)(uint32_t parent_handle, uint32_t *obj_handles, uint32_t max_handles);
    uint32_t (*GetParentObject)(uint32_t handle);
    uint16_t (*GetObjectFormat)(uint32_t handle);
    uint8_t  (*GetObjectName_len)(uint32_t handle); /* кол-во UTF-16 символов включая '\0' */
    void     (*GetObjectName)(uint32_t handle, uint8_t obj_len, uint16_t *buf);
    uint64_t (*GetObjectSize)(uint32_t handle);
    uint64_t (*GetMaxCapability)(void);
    uint64_t (*GetFreeSpaceInBytes)(void);
    uint32_t (*GetNewIndex)(uint16_t objformat);
    void     (*WriteData)(uint32_t len, const uint8_t *buff); /* len == 0 -> завершение записи */
    uint16_t (*DeleteObject)(uint32_t handle);
    void     (*Cancel)(uint32_t phase);
} musb_mtp_ops_t;

void mtp_register(musb_dev_t *dev,
                  uint8_t iface_num,
                  uint8_t ep_in,
                  uint8_t ep_out,
                  uint8_t ep_notify,
                  const musb_mtp_ops_t *ops);

/* Асинхронная отправка события (например, MTP_EVENT_OBJECTADDED) по Interrupt IN */
bool mtp_send_event(uint16_t event_code, uint32_t param1);

extern const musb_mtp_ops_t g_mtp_mem_ops;
extern const musb_mtp_ops_t g_mtp_fatfs_ops;

#ifdef __cplusplus
}
#endif

#endif /* MUSB_MTP_H_ */
