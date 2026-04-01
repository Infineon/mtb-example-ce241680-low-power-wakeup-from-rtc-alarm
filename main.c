/*******************************************************************************
* File Name:   main.c
*
* Description: This is the source code for MCU switching between power modes 
*              application for ModusToolbox, and demonstrates how to transition
*              MCU to the following power states:
*              - Power states - Active / Sleep / Deep Sleep / Hibernate
*
* Related Document: See README.md
*
*
*******************************************************************************
 * (c) 2025, Infineon Technologies AG, or an affiliate of Infineon
 * Technologies AG. All rights reserved.
 * This software, associated documentation and materials ("Software") is
 * owned by Infineon Technologies AG or one of its affiliates ("Infineon")
 * and is protected by and subject to worldwide patent protection, worldwide
 * copyright laws, and international treaty provisions. Therefore, you may use
 * this Software only as provided in the license agreement accompanying the
 * software package from which you obtained this Software. If no license
 * agreement applies, then any use, reproduction, modification, translation, or
 * compilation of this Software is prohibited without the express written
 * permission of Infineon.
 *
 * Disclaimer: UNLESS OTHERWISE EXPRESSLY AGREED WITH INFINEON, THIS SOFTWARE
 * IS PROVIDED AS-IS, WITH NO WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
 * INCLUDING, BUT NOT LIMITED TO, ALL WARRANTIES OF NON-INFRINGEMENT OF
 * THIRD-PARTY RIGHTS AND IMPLIED WARRANTIES SUCH AS WARRANTIES OF FITNESS FOR A
 * SPECIFIC USE/PURPOSE OR MERCHANTABILITY.
 * Infineon reserves the right to make changes to the Software without notice.
 * You are responsible for properly designing, programming, and testing the
 * functionality and safety of your intended application of the Software, as
 * well as complying with any legal requirements related to its use. Infineon
 * does not guarantee that the Software will be free from intrusion, data theft
 * or loss, or other breaches ("Security Breaches"), and Infineon shall have
 * no liability arising out of any Security Breaches. Unless otherwise
 * explicitly approved by Infineon, the Software may not be used in any
 * application where a failure of the Product or any consequences of the use
 * thereof can reasonably be expected to result in personal injury.
*******************************************************************************/

/*******************************************************************************
* Header Files
*******************************************************************************/
#include <time.h>
#include "cybsp.h"
#include "cy_pdl.h"
#include "mtb_hal.h"
#include "cy_retarget_io.h"

/******************************************************************************
* Macros
*******************************************************************************/
/* Assign the RTC interrupt number and priority */
#if defined(CY_DEVICE_XMC5000)
 #define RTC_IRQ_NUM            (NvicMux0_IRQn)
 #define RTC_INTR_NUM           ((RTC_IRQ_NUM << CY_SYSINT_INTRSRC_MUXIRQ_SHIFT) | srss_interrupt_backup_IRQn)
 #define RTC_INTR_PRIORITY      (3u)
#endif

/* Constants to define LONG and SHORT presses on User Button (x10 = ms) */
#define SHORT_PRESS_COUNT       10u     /* 100 ms < press < 2 sec */
#define LONG_PRESS_COUNT        200u    /* press > 2 sec */

/* Glitch delays */
#define SHORT_GLITCH_DELAY_MS   10u     /* in ms */
#define LONG_GLITCH_DELAY_MS    100u    /* in ms */

/* User button press delay*/
#define USER_BTN_PRESS_DELAY    10u     /* in ms */

/* Switch event definition */
typedef enum
{
    SWITCH_NO_EVENT     = 0u,
    SWITCH_SHORT_PRESS  = 1u,
    SWITCH_LONG_PRESS   = 2u,
} en_switch_event_t;

/* The size of print string buffer */
#define STRING_BUFFER_SIZE      80u

/*******************************************************************************
* Global Variables
*******************************************************************************/
/* For the Retarget-IO (Debug UART) usage */
static cy_stc_scb_uart_context_t  DEBUG_UART_context;   /* Debug UART context */
static mtb_hal_uart_t DEBUG_UART_hal_obj;               /* Debug UART HAL object */

/* RTC interrupt configuration */
const cy_stc_sysint_t rtcIntrCfg =
{
    .intrSrc = (cy_sysint_int_src_t)RTC_INTR_NUM,
    .intrPriority = RTC_INTR_PRIORITY
};

/*******************************************************************************
* Function Prototypes
*******************************************************************************/
/* Get user button event */
en_switch_event_t get_switch_event(void);

/* RTC interrupt handler */
void rtc_interrupt_handler(void);

/* Print current date/time and string */
void debug_printf(const char *str);

/* Set RTC alarm */
void set_rtc_alarm_date_time(void);

/*******************************************************************************
* Function Definitions
*******************************************************************************/

/*******************************************************************************
* Function Name: main
*********************************************************************************
* Summary:
* This is the main function.
*
* Parameters:
*  void
*
* Return:
*  int
*
*******************************************************************************/
int main(void)
{
    cy_rslt_t result;

    /* Initialize the device and board peripherals */
    result = cybsp_init();
    /* Board init failed. Stop program execution */
    if (result != CY_RSLT_SUCCESS)
    {
        CY_ASSERT(0);
    }

    /* Check the IO status. If current status is frozen, unfreeze the system. */
    if (Cy_SysPm_GetIoFreezeStatus())
    {
        /* Unfreeze the system */
        Cy_SysPm_IoUnfreeze();
    }

    /* Initialize the debug UART */
    result = Cy_SCB_UART_Init(DEBUG_UART_HW, &DEBUG_UART_config, &DEBUG_UART_context);
    /* UART init failed. Stop program execution */
    if (result != CY_RSLT_SUCCESS)
    {
        CY_ASSERT(0);
    }
    Cy_SCB_UART_Enable(DEBUG_UART_HW);

    /* Setup the HAL UART */
    result = mtb_hal_uart_setup(&DEBUG_UART_hal_obj, &DEBUG_UART_hal_config, &DEBUG_UART_context, NULL);
    /* HAL UART init failed. Stop program execution */
    if (result != CY_RSLT_SUCCESS)
    {
        CY_ASSERT(0);
    }

    /* Initialize retarget-io to use the debug UART port */
    result = cy_retarget_io_init(&DEBUG_UART_hal_obj);
    /* retarget-io init failed. Stop program execution */
    if (result != CY_RSLT_SUCCESS)
    {
        CY_ASSERT(0);
    }

    /* \x1b[2J\x1b[;H - ANSI ESC sequence for clear screen */
    printf("\x1b[2J\x1b[;H");
    printf("********************************************************************************\r\n");
    printf("Low power wakeup from RTC alarm example\r\n");
    printf("********************************************************************************\r\n");
    printf("Short press the kit button to DeepSleep mode, long press the kit button to Hibernate mode.\r\n\r\n");

    /* Check the reset reason */
    if(CY_SYSLIB_RESET_HIB_WAKEUP == (Cy_SysLib_GetResetReason() & CY_SYSLIB_RESET_HIB_WAKEUP))
    {
        /* Wait a bit to avoid glitches from the button press */
        Cy_SysLib_Delay(LONG_GLITCH_DELAY_MS);
        /* The reset has occurred on a wakeup from Hibernate power mode */
        debug_printf("Wake up from the Hibernate mode.\r\n");
    }
    else
    {
        /* Select ILO0 for RTC clock */
        Cy_RTC_SelectClockSource(CY_RTC_CLK_SELECT_ILO);
        /* Initialize RTC */
        if(CY_RTC_SUCCESS != Cy_RTC_Init(&RTC_config))
        {
            CY_ASSERT(0);
        }
    }
    Cy_SysLib_ClearResetReason();

    /* Clear RTC interrupt */
    Cy_RTC_ClearInterrupt(CY_RTC_INTR_MASK);
    /* Enable RTC alarm interrupt */
    Cy_RTC_SetInterruptMask(CY_RTC_INTR_ALARM1);

    /* Configure RTC interrupt */
    Cy_SysInt_Init(&rtcIntrCfg, rtc_interrupt_handler);
    NVIC_ClearPendingIRQ(RTC_IRQ_NUM);
    NVIC_EnableIRQ(RTC_IRQ_NUM);

    /* Print the current date and time by UART */
    debug_printf("Current date and time.\r\n");

    /* Enable global interrupts */
    __enable_irq();

    for(;;)
    {
        switch (get_switch_event())
        {
            case SWITCH_SHORT_PRESS:
                debug_printf("Device entered into DeepSleep mode.\r\n");
                /* Set the RTC generate alarm after 10 seconds */
                set_rtc_alarm_date_time();
                /* Print out the information, wait a bit to UART output */
                Cy_SysLib_Delay(LONG_GLITCH_DELAY_MS);

                /* Go to deep sleep */
                Cy_SysPm_CpuEnterDeepSleep(CY_SYSPM_WAIT_FOR_INTERRUPT);

                debug_printf("Wake up from the DeepSleep mode.\r\n\r\n");
                break;

            case SWITCH_LONG_PRESS:
                debug_printf("Device entered into Hibernate mode.\r\n");
                /* Set the RTC generate alarm after 10 seconds */
                set_rtc_alarm_date_time();
                /* Print out the information, wait a bit to UART output */
                Cy_SysLib_Delay(LONG_GLITCH_DELAY_MS);

                /* Configure wakeup source for Hibernate mode */
                Cy_SysPm_SetHibernateWakeupSource(CY_SYSPM_HIBERNATE_RTC_ALARM);

                /* Go to Hibernate mode */
                Cy_SysPm_SystemEnterHibernate();
                break;

            default:
                break;
        }
    }
}

/*******************************************************************************
* Function Name: get_switch_event
****************************************************************************//**
* Summary:
*  Returns how the User button was pressed:
*  - SWITCH_NO_EVENT: No press 
*  - SWITCH_SHORT_PRESS: Short press was detected
*  - SWITCH_LONG_PRESS: Long press was detected
*
* Return:
*  Switch event that occurred, if any. 
*
*******************************************************************************/
en_switch_event_t get_switch_event(void)
{
    en_switch_event_t event = SWITCH_NO_EVENT;
    uint32_t pressCount = 0;

    /* Check if User button is pressed */
    while (Cy_GPIO_Read(CYBSP_USER_BTN_PORT, CYBSP_USER_BTN_PIN) == CYBSP_BTN_PRESSED)
    {
        /* Wait for 10 ms */
        Cy_SysLib_Delay(SHORT_GLITCH_DELAY_MS);

        /* Increment counter. Each count represents 10 ms */
        pressCount++;
    }

    /* Check for how long the button was pressed */
    if (pressCount > LONG_PRESS_COUNT)
    {
        event = SWITCH_LONG_PRESS;
    }
    else if (pressCount > SHORT_PRESS_COUNT)
    {
        event = SWITCH_SHORT_PRESS;
    }

    /* Add a delay to avoid glitches */
    Cy_SysLib_Delay(SHORT_GLITCH_DELAY_MS);

    return event;
}

/*******************************************************************************
* Function Name: rtc_interrupt_handler
********************************************************************************
* Summary:
* This is the interrupt handler function for the RTC interrupt.
*
* Parameters:
*  none
*
*******************************************************************************/
void rtc_interrupt_handler(void)
{
    Cy_RTC_Interrupt(NULL, false);
}

/*******************************************************************************
* Function Name: convertRTCStructToTmStruct
********************************************************************************
* Summary:
* This function converts the RTC data structure to struct tm.
*
* Parameters:
*  rtcStruct      Point to RTC data structure.
*  tmStruct       Output the converted tm structure. 
*
* Return:
*  void
*
*******************************************************************************/
static void convertRTCStructToTmStruct(const cy_stc_rtc_config_t *rtcStruct, struct tm *tmStruct)
{
    if((rtcStruct != NULL) && (tmStruct != NULL))
    {
        tmStruct->tm_sec  = rtcStruct->sec;
        tmStruct->tm_min  = rtcStruct->min;
        tmStruct->tm_hour = rtcStruct->hour;
        tmStruct->tm_mday = rtcStruct->date;
        tmStruct->tm_mon  = rtcStruct->month - 1;
        /* RTC data year, range [0-99], Starting from the year 1900 */
        tmStruct->tm_year = rtcStruct->year + 100u; /* Year + 2000u - 1900u */
    }
}

/*******************************************************************************
* Function Name: printTimeStr
********************************************************************************
* Summary:
* This function prints out the date/time and user string.
*
* Parameters:
* dateTime  Point to date/timer structure.
*  str      Point to the user print string.
*
* Return:
*  void
*
*******************************************************************************/
static void printTimeStr(const struct tm *dateTime, const char *str)
{
    if((dateTime != NULL) && (str != NULL))
    {
        char buffer[STRING_BUFFER_SIZE];

        /* strftime() is a C library function which is used to format date and time into string.
        * It comes under the header file "time.h" which is included by HAL (See
        * http://www.cplusplus.com/reference/ctime/strftime/)
        */
        strftime(buffer, sizeof(buffer), "%X %F", dateTime);
        /* Print the the current date and time and user string */
        printf("%s: %s", buffer, str);
    }
}

/*******************************************************************************
* Function Name: debug_printf
********************************************************************************
* Summary:
* This function print out the current date time and user string.
*
* Parameters:
*  str      Point to the user print string.
*
* Return:
*  void
*
*******************************************************************************/
void debug_printf(const char *str)
{
    cy_stc_rtc_config_t current_date_time = {0};
    struct tm current_tm = {0};

    /* Get the current time and date from the RTC peripheral */
    Cy_RTC_GetDateAndTime(&current_date_time);

    /* Convert structure format */
    convertRTCStructToTmStruct(&current_date_time, &current_tm);

    /* Print date/time and string */
    printTimeStr(&current_tm, str);
}

/*******************************************************************************
* Function Name: set_rtc_alarm_date_time
********************************************************************************
* Summary:
*  This functions sets the RTC alarm date and time.
*
* Parameter:
*  void
*
*******************************************************************************/
void set_rtc_alarm_date_time(void)
{
    cy_stc_rtc_config_t current_date_time = {0};
    struct tm current_tm= {0};
    time_t seconds = 0;
    struct tm *alarm_tm;
    cy_en_rtc_status_t result;

    /* Get the current time and date from the RTC peripheral */
    Cy_RTC_GetDateAndTime(&current_date_time);

    /* Convert structure format */
    convertRTCStructToTmStruct(&current_date_time, &current_tm);
    /* Print the current time */
    printTimeStr(&current_tm, "RTC alarm will be generated after 10 seconds\r\n");

    /* Convert the time to the number of seconds since the year 1900 */
    seconds = mktime(&current_tm);
    if(seconds == (time_t)-1)
    {
        CY_ASSERT(0);
    }
    /* Set alarm time = current time + 10 seconds */
    seconds += 10;
    /* Convert the seconds to time structure */
    alarm_tm = localtime(&seconds);
    if(alarm_tm != NULL)
    {
        /* Set the RTC alarm for the specified number of seconds in the future */
        result = Cy_RTC_SetAlarmDateAndTimeDirect(alarm_tm->tm_sec, alarm_tm->tm_min, \
            alarm_tm->tm_hour, alarm_tm->tm_mday, alarm_tm->tm_mon + 1, CY_RTC_ALARM_1);
        if (result != CY_RTC_SUCCESS)
        {
            CY_ASSERT(0);
        }
    }
}

/* [] END OF FILE */
