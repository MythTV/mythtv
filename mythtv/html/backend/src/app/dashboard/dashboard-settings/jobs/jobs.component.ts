import { AfterViewInit, Component, Input, OnInit, ViewChild } from '@angular/core';
import { NgForm, FormsModule } from '@angular/forms';
import { TranslateService, TranslatePipe } from '@ngx-translate/core';
import { MythService } from '../../../services/myth.service';
import { ButtonModule } from 'primeng/button';
import { MessageModule } from 'primeng/message';

import { InputNumberModule } from 'primeng/inputnumber';
import { InputTextModule } from 'primeng/inputtext';
import { CheckboxModule } from 'primeng/checkbox';
import { SharedModule } from 'primeng/api';
import { CardModule } from 'primeng/card';
import { SelectModule } from 'primeng/select';
import { DashboardSettingsComponent } from '../dashboard-settings.component';

@Component({
    selector: 'app-jobs',
    templateUrl: './jobs.component.html',
    styleUrls: ['./jobs.component.css'],
    imports: [FormsModule, CardModule, SharedModule, SelectModule, CheckboxModule, InputNumberModule, InputTextModule, MessageModule, ButtonModule, TranslatePipe]
})
export class JobsComponent implements OnInit, AfterViewInit {

    @ViewChild("jobs") currentForm!: NgForm;
    @Input() parent!: DashboardSettingsComponent;
    @Input() tabIndex!: number;


    // COMM_DETECT_BLANK       = 0x00000001,
    // COMM_DETECT_SCENE       = 0x00000002,
    // COMM_DETECT_LOGO        = 0x00000004,
    // COMM_DETECT_2           = 0x00000100, (Experimental)
    // COMM_DETECT_PREPOSTROLL = 0x00000200,

    methodList = [
        { Label: 'dashboard.jobs.method_all', Value: 7 },
        { Label: 'dashboard.jobs.method_ai', Value: 1024 },
        { Label: 'dashboard.jobs.method_blank', Value: 1 },
        { Label: 'dashboard.jobs.method_blank_scene', Value: 3 },
        { Label: 'dashboard.jobs.method_scene', Value: 2 },
        { Label: 'dashboard.jobs.method_logo', Value: 4 },
        { Label: 'dashboard.jobs.method_exp_blank_logo', Value: 261 },
        { Label: 'dashboard.jobs.method_roll_blank_scene', Value: 515 },
    ];

    aiDeviceList = [
        { Label: 'dashboard.jobs.aidevice_auto', Value: 'AUTO' },
        { Label: 'dashboard.jobs.aidevice_igpu', Value: 'IGPU' },
        { Label: 'dashboard.jobs.aidevice_dgpu', Value: 'DGPU' },
        { Label: 'dashboard.jobs.aidevice_cpu', Value: 'CPU' },
    ];

    successCount = 0;
    errorCount = 0;

    hostName = '';
    CommercialSkipMethod = 7;
    CommFlagFast = false;
    AggressiveCommDetect = true;
    DeferAutoTranscodeDays = 0;
    AICommDetectDevice = 'AUTO';
    AICommDetectOllamaEnable = false;
    AICommDetectOllamaUrl = 'http://localhost:11434';
    AICommDetectOllamaModel = 'qwen2.5vl:7b';
    AICommDetectOllamaPromptFile = '';

    constructor(private mythService: MythService,
        private translate: TranslateService) {
    }
    ngOnInit(): void {
        this.loadTranslations();
        this.loadValues();
        this.markPristine();
        this.parent.children[this.tabIndex] = this;
    }

    loadTranslations() {
        this.methodList.forEach((entry) =>
            this.translate.stream(entry.Label).subscribe(data => entry.Label = data));
        this.aiDeviceList.forEach((entry) =>
            this.translate.stream(entry.Label).subscribe(data => entry.Label = data));
    }

    ngAfterViewInit() {
    }

    dirty() {
        return this.currentForm.dirty;
    }

    loadValues() {
        this.mythService.GetSetting({ HostName: '_GLOBAL_', Key: "CommercialSkipMethod", Default: "7" })
            .subscribe({
                next: data => this.CommercialSkipMethod = Number(data.String),
                error: () => this.errorCount++
            });
        this.mythService.GetSetting({ HostName: '_GLOBAL_', Key: "CommFlagFast", Default: "0" })
            .subscribe({
                next: data => this.CommFlagFast = (data.String == "1"),
                error: () => this.errorCount++
            });
        this.mythService.GetSetting({ HostName: '_GLOBAL_', Key: "AggressiveCommDetect", Default: "0" })
            .subscribe({
                next: data => this.AggressiveCommDetect = (data.String == "1"),
                error: () => this.errorCount++
            });
        this.mythService.GetSetting({ HostName: '_GLOBAL_', Key: "DeferAutoTranscodeDays", Default: "7" })
            .subscribe({
                next: data => this.DeferAutoTranscodeDays = Number(data.String),
                error: () => this.errorCount++
            });
        this.mythService.GetHostName().subscribe({
            next: hostData => {
                this.hostName = hostData.String;
                this.mythService.GetSetting({
                    HostName: this.hostName, Key: "AICommDetectDevice",
                    Default: "AUTO"
                }).subscribe({
                    next: data =>
                        this.AICommDetectDevice = data.String || 'AUTO',
                    error: () => this.errorCount++
                });
            },
            error: () => this.errorCount++
        });
        this.mythService.GetSetting({
            HostName: '_GLOBAL_', Key: "AICommDetectOllamaEnable",
            Default: "0"
        }).subscribe({
            next: data =>
                this.AICommDetectOllamaEnable = (data.String == "1"),
            error: () => this.errorCount++
        });
        this.mythService.GetSetting({
            HostName: '_GLOBAL_', Key: "AICommDetectOllamaUrl",
            Default: "http://localhost:11434"
        }).subscribe({
            next: data =>
                this.AICommDetectOllamaUrl =
                    data.String || 'http://localhost:11434',
            error: () => this.errorCount++
        });
        this.mythService.GetSetting({
            HostName: '_GLOBAL_', Key: "AICommDetectOllamaModel",
            Default: "qwen2.5vl:7b"
        }).subscribe({
            next: data =>
                this.AICommDetectOllamaModel =
                    data.String || 'qwen2.5vl:7b',
            error: () => this.errorCount++
        });
        this.mythService.GetSetting({
            HostName: '_GLOBAL_', Key: "AICommDetectOllamaPromptFile",
            Default: ""
        }).subscribe({
            next: data =>
                this.AICommDetectOllamaPromptFile = data.String || '',
            error: () => this.errorCount++
        });
    }

    markPristine() {
        setTimeout(() => {
            this.currentForm.form.markAsPristine();
            this.parent.showDirty();
        }, 100);
    }

    swObserver = {
        next: (x: any) => {
            if (x.bool)
                this.successCount++;
            else {
                this.errorCount++;
                if (this.currentForm)
                    this.currentForm.form.markAsDirty();
            }
        },
        error: (err: any) => {
            console.error(err);
            this.errorCount++;
            if (this.currentForm)
                this.currentForm.form.markAsDirty();
        },
    };

    saveForm() {
        this.successCount = 0;
        this.errorCount = 0;

        this.mythService.PutSetting({
            HostName: '_GLOBAL_', Key: "CommercialSkipMethod",
            Value: String(this.CommercialSkipMethod)
        }).subscribe(this.swObserver);
        this.mythService.PutSetting({
            HostName: '_GLOBAL_', Key: "CommFlagFast",
            Value: this.CommFlagFast ? "1" : "0"
        }).subscribe(this.swObserver);
        this.mythService.PutSetting({
            HostName: '_GLOBAL_', Key: "AggressiveCommDetect",
            Value: this.AggressiveCommDetect ? "1" : "0"
        }).subscribe(this.swObserver);
        this.mythService.PutSetting({
            HostName: '_GLOBAL_', Key: "DeferAutoTranscodeDays",
            Value: String(this.DeferAutoTranscodeDays)
        }).subscribe(this.swObserver);
        if (this.hostName) {
            this.mythService.PutSetting({
                HostName: this.hostName, Key: "AICommDetectDevice",
                Value: this.AICommDetectDevice
            }).subscribe(this.swObserver);
        }
        this.mythService.PutSetting({
            HostName: '_GLOBAL_', Key: "AICommDetectOllamaEnable",
            Value: this.AICommDetectOllamaEnable ? "1" : "0"
        }).subscribe(this.swObserver);
        this.mythService.PutSetting({
            HostName: '_GLOBAL_', Key: "AICommDetectOllamaUrl",
            Value: this.AICommDetectOllamaUrl.trim() ||
                'http://localhost:11434'
        }).subscribe(this.swObserver);
        this.mythService.PutSetting({
            HostName: '_GLOBAL_', Key: "AICommDetectOllamaModel",
            Value: this.AICommDetectOllamaModel.trim() || 'qwen2.5vl:7b'
        }).subscribe(this.swObserver);
        this.mythService.PutSetting({
            HostName: '_GLOBAL_', Key: "AICommDetectOllamaPromptFile",
            Value: this.AICommDetectOllamaPromptFile.trim()
        }).subscribe(this.swObserver);
    }
}
