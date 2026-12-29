import { Component, OnInit } from '@angular/core';
import { Observable } from 'rxjs';
import { GuideService } from '../services/guide.service';
import { Channel } from '../services/interfaces/channel.interface';
import { ProgramGuide } from '../services/interfaces/programguide.interface';
import { TranslateService, TranslationChangeEvent, TranslatePipe } from '@ngx-translate/core';
import { ScheduleLink, SchedulerSummary, ScheduleComponent } from '../schedule/schedule.component';
import { ScheduleOrProgram } from '../services/interfaces/program.interface';
import { GetProgramListRequest } from '../services/interfaces/guide.interface';
import { ChannelGroup } from '../services/interfaces/channelgroup.interface';
import { ActivatedRoute } from '@angular/router';
import { LegendComponent } from './components/legend/legend.component';
import { DialogModule } from 'primeng/dialog';
import { ProgramsComponent } from '../dashboard/programs/programs.component';
import { ProgramEntryComponent } from './components/programentry/programentry.component';
import { ChannelIconComponent } from './components/channelicon/channelicon.component';
import { TimebarComponent } from './components/timebar/timebar.component';
import { SharedModule } from 'primeng/api';
import { DataViewModule } from 'primeng/dataview';
import { CheckboxModule } from 'primeng/checkbox';
import { RippleModule } from 'primeng/ripple';
import { ButtonModule } from 'primeng/button';
import { TooltipModule } from 'primeng/tooltip';
import { FormsModule } from '@angular/forms';

import { DatePicker } from "primeng/datepicker";
import { SelectModule } from 'primeng/select';

@Component({
    selector: 'app-guide',
    templateUrl: './guide.component.html',
    styleUrls: ['./guide.component.css'],
    imports: [FormsModule, TooltipModule, ButtonModule, RippleModule, CheckboxModule, DataViewModule, SharedModule, TimebarComponent, ChannelIconComponent, ProgramEntryComponent, ProgramsComponent, ScheduleComponent, DialogModule, LegendComponent, TranslatePipe, DatePicker, SelectModule]
})
export class GuideComponent implements OnInit, SchedulerSummary {


    m_guideData$!: Observable<ProgramGuide>;
    m_startDate: Date = new Date();
    m_pickerDate: Date = new Date();
    m_endDate: Date = new Date();
    channelGroups: ChannelGroup[] = [];
    m_channelData: Channel[] = [];
    m_channelTotal: number = 10;
    m_rows: number = 10;
    m_programGuide!: ProgramGuide;
    listPrograms: ScheduleOrProgram[] = [];
    allGroup: ChannelGroup = {
        GroupId: 0,
        Name: this.translate.instant('settings.chanedit.all'),
        Password: ''
    }
    channelGroup: ChannelGroup = this.allGroup;
    channel!: Channel;
    loaded = false;
    refreshing = false;
    timeChange = false;
    inter: ScheduleLink = { summaryComponent: this };
    // display Type
    readonly GRID = 1;
    readonly CHANNEL = 2;
    readonly TITLESEARCH = 3;
    readonly PEOPLESEARCH = 4;
    readonly FULLSEARCH = 5;
    readonly CATSEARCH = 6;
    readonly ANYSEARCH = 7;
    displayType = this.GRID;
    searchValue = '';
    showLegend = false;
    startChanid?: number;
    startTime?: Date;
    startSchedule?: boolean;
    startGroup?: number;
    onlyNew = false;
    onlyMovies = false;
    groupByList = [
        { Value: 'None', Name: 'dashboard.guide.groupby.None' },
        { Value: 'ChanNum', Name: 'dashboard.guide.groupby.ChanNum' },
        { Value: 'CallSign', Name: 'dashboard.guide.groupby.CallSign' },
        { Value: 'ProgramId', Name: 'dashboard.guide.groupby.ProgramId' },
    ];
    groupBy = this.groupByList[0];
    runningTime: Date = new Date(0);
  channelDropdownWidth = '20ch';

    constructor(private guideService: GuideService, private route: ActivatedRoute,
        private translate: TranslateService) {
        this.translate.onLangChange.subscribe((event: TranslationChangeEvent) => {
            this.switchLanguage(event.lang);
        });
        this.groupByList.forEach(element => {
            this.translate.stream(element.Name).subscribe(data => {
                element.Name = data;
            });
        });
        let wantedId = localStorage.getItem("GuideGroupBy");
        if (wantedId) {
            let groupBy = this.groupByList.find(element => element.Value == wantedId);
            if (groupBy)
                this.groupBy = groupBy;
        }
        localStorage.setItem("GuideGroupBy", this.groupBy.Value);
    }


    ngOnInit(): void {
        this.startChanid = this.route.snapshot.queryParams.Chanid;
        let reqDate;
        reqDate = new Date(this.route.snapshot.queryParams.StartTime);
        if (Number.isNaN(reqDate.valueOf())) {
            reqDate = new Date(Number(this.route.snapshot.queryParams.StartTime));
        }
        if (Number.isNaN(reqDate.valueOf()))
            reqDate = undefined;
        if (reqDate)
            this.startTime = reqDate;
        else
            this.startTime = undefined;
        this.startSchedule = this.route.snapshot.queryParams.Schedule;
        this.fetchData(this.startTime);
    }

    switchLanguage(language: string): void {
        this.translate.use(language);
    }

    fetchData(reqDate?: Date): void {
        if (this.channelGroups.length == 0) {
            this.guideService.GetChannelGroupList(false).subscribe(
                data => {
                    this.channelGroups = data.ChannelGroupList.ChannelGroups;
                    this.channelGroups.unshift(this.allGroup);
                    let wantedGroup = localStorage.getItem("ChannelGroup");
                    if (!wantedGroup)
                        wantedGroup = this.allGroup.Name;
                    if (this.route.snapshot.queryParams.ChannelGroup)
                        wantedGroup = this.route.snapshot.queryParams.ChannelGroup;
                    let group = this.channelGroups.find((entry) =>
                        entry.Name == wantedGroup);
                    if (group)
                        this.channelGroup = group;
                    localStorage.setItem("ChannelGroup", this.channelGroup.Name);
                    this.fetchGuide(reqDate);
                });
        }
        else
            this.fetchGuide(reqDate);
    }

    fetchGuide(reqDate?: Date) {
        this.guideService.GetProgramGuide(reqDate, this.channelGroup.GroupId).subscribe(data => {
            this.m_programGuide = data;
            this.m_startDate = new Date(data.ProgramGuide.StartTime);
      // Keep the time the user picked; fall back to the guide start when no date was chosen
      this.m_pickerDate = reqDate ? new Date(reqDate) : new Date(this.m_startDate);
            this.m_endDate = new Date(data.ProgramGuide.EndTime);
            this.m_channelData = data.ProgramGuide.Channels;
            this.m_channelTotal = data.ProgramGuide.TotalAvailable;
            this.loaded = true;
            this.refreshing = false;
            this.timeChange = false;
            if (this.startChanid) {
                setTimeout(() => {
                    const element = document.getElementById('Chan' + this.startChanid);
                    element?.scrollIntoView();
                    if (this.startSchedule) {
                        let chan = this.m_programGuide.ProgramGuide.Channels
                            .find((entry) => entry.ChanId == this.startChanid);
                        if (chan) {
                            let prog = chan.Programs.find((entry) =>
                                this.startTime?.valueOf() == new Date(entry.StartTime).valueOf());
                            if (prog)
                                this.inter.sched?.open(prog, chan);
                        }
                    }
                    this.startChanid = undefined;
                }, 100);
            }
        });
    }

    fetchDetails() {
    const { windowStart, windowEnd } = this.getWindow();

        let request: GetProgramListRequest = {
            Details: true,
      StartTime: new Date(windowStart.getTime() + 1000).toISOString(),
      EndTime: windowEnd.toISOString(),
            GroupBy: this.groupBy.Value
        };

        if (this.searchValue == "") {
            if (this.onlyMovies || this.onlyNew)
                this.displayType = this.ANYSEARCH
        }
        switch (this.displayType) {
            case this.CHANNEL:
                request.ChanId = this.channel.ChanId;
                break;
            case this.TITLESEARCH:
                request.TitleFilter = this.searchValue;
                break;
            case this.PEOPLESEARCH:
                request.PersonFilter = this.searchValue;
                break;
            case this.FULLSEARCH:
                request.KeywordFilter = this.searchValue;
                break;
            case this.CATSEARCH:
                request.CategoryFilter = this.searchValue;
                break;
            case this.ANYSEARCH:
                break;
        }
        request.OnlyNew = this.onlyNew;
        if (this.onlyMovies)
            request.CatType = 'movie';
        request.Count = 10000;
        this.listPrograms = [];
        this.guideService.GetProgramList(request).subscribe(data => {
      this.listPrograms = this.filterToWindow(data.ProgramList.Programs, windowStart, windowEnd);
            this.loaded = true;
            this.refreshing = false;
        });
    }

    inDisplayWindow(startTime: string, endTime: string): boolean {
        let p_start = new Date(startTime);
        let p_end = new Date(endTime);
        let w_start = new Date(this.m_startDate);
        let w_end = new Date(this.m_endDate);
        if (p_end <= w_start) {
            return false;
        }
        if (p_start >= w_end) {
            return false;
        }
        return (p_start < w_end);
    }

    onDateChange(): void {
        if (!this.m_pickerDate)
            this.m_pickerDate = new Date();
        if (this.m_pickerDate.getTime() == this.m_startDate.getTime())
            return;
        this.m_startDate = new Date(this.m_pickerDate);
        this.timeChange = true;
        this.refresh();
    }

    refresh(): void {
        this.runningTime.setTime(0);
        this.refreshing = true;
        localStorage.setItem("ChannelGroup", this.channelGroup.Name);
        localStorage.setItem("GuideGroupBy", this.groupBy.Value);
        switch (this.displayType) {
            case this.GRID:
                if (this.m_startDate) {
                    this.refreshing = true;
                    this.fetchData(this.m_startDate);
                }
                break;
            case this.CHANNEL:
            case this.TITLESEARCH:
            case this.PEOPLESEARCH:
            case this.FULLSEARCH:
            case this.CATSEARCH:
            case this.ANYSEARCH:
                this.refreshing = true;
                this.fetchDetails();
                break;
        }
    }

    keydown(event: KeyboardEvent) {
        if (event.key == "Enter")
            this.titleSearch();
    }

    onChannel(channel: Channel) {
        this.channel = channel;
        this.displayType = this.CHANNEL;
        this.refresh();
    }

    onGrid() {
        this.displayType = this.GRID;
        this.onlyNew = false;
        this.onlyMovies = false;
        this.refresh();
    }

    titleSearch() {
        this.searchValue = this.searchValue.trim();
        if (this.searchValue.length > 1) {
            this.displayType = this.TITLESEARCH;
            this.refresh();
        }
        else
            this.anySearch();
    }

    peopleSearch() {
        this.searchValue = this.searchValue.trim();
        if (this.searchValue.length > 1) {
            this.displayType = this.PEOPLESEARCH;
            this.refresh();
        }
        else
            this.anySearch();
    }

    fullSearch() {
        this.searchValue = this.searchValue.trim();
        if (this.searchValue.length > 1) {
            this.displayType = this.FULLSEARCH;
            this.refresh();
        }
        else
            this.anySearch();
    }

    anySearch() {
        if (this.onlyMovies || this.onlyNew || this.searchValue) {
            this.refresh();
        }
        else
            this.onGrid();
    }

    catSearch() {
        this.searchValue = this.searchValue.trim();
        if (this.searchValue.length > 1) {
            this.displayType = this.CATSEARCH;
            this.refresh();
        }
        else
            this.anySearch();
    }


    newSearch() {
        if (this.displayType == this.GRID) {
            this.displayType = this.ANYSEARCH;
            this.onlyNew = true;
            this.refresh();
        } else
            this.anySearch();
    }

    movieSearch() {
        if (this.displayType == this.GRID) {
            this.displayType = this.ANYSEARCH;
            this.onlyMovies = true;
            this.refresh();
        } else
            this.anySearch();
    }

  private getWindow(): { windowStart: Date; windowEnd: Date } {
    // Keep the selected time as the start of the window
    const windowStart = new Date(this.m_pickerDate);

    // End at midnight at the end of the selected day
    const windowEnd = new Date(this.m_pickerDate);
    windowEnd.setHours(24, 0, 0, 0);

    return { windowStart, windowEnd };
  }

  private filterToWindow(programs: any[], windowStart: Date, windowEnd: Date): any[] {
    return programs.filter(p => {
      const start = new Date(p.StartTime).getTime();
      const end = new Date(p.EndTime).getTime();
      // Keep programs that overlap the window
      return end > windowStart.getTime() && start < windowEnd.getTime();
    });
  }

  onChannelChange(event: any): void {
    this.channel = event.value;
    this.loaded = false;
    this.refreshing = true;
    this.listPrograms = [];

    const { windowStart, windowEnd } = this.getWindow();

    let request: GetProgramListRequest = {
      Details: true,
      // 1 second after the selected time, matching the backend's expected behaviour
      StartTime: new Date(windowStart.getTime() + 1000).toISOString(),
      EndTime: windowEnd.toISOString(),
      GroupBy: this.groupBy.Value,
      ChanId: this.channel.ChanId,
      Count: 10000,
      OnlyNew: this.onlyNew
    };

    if (this.onlyMovies)
      request.CatType = 'movie';

    this.guideService.GetProgramList(request).subscribe(data => {
      const programs = this.filterToWindow(data.ProgramList.Programs, windowStart, windowEnd);

      this.listPrograms = programs;

      if (this.m_programGuide?.ProgramGuide?.Channels) {
        const selectedChannel = this.m_programGuide.ProgramGuide.Channels.find(
          ch => ch.ChanId === this.channel.ChanId
        );

        if (selectedChannel) {
          selectedChannel.Programs = programs;
        }
      }

      this.loaded = true;
      this.refreshing = false;
    });
  }

  channelList(): any[] {
    return this.m_programGuide?.ProgramGuide?.Channels ?? [];
  }

  nextChannel(): void {
    const channels = this.channelList();
    if (!this.channel || channels.length < 2) {
      return;
    }
    const index = channels.findIndex(ch => ch.ChanId === this.channel.ChanId);
    const next = channels[(index + 1) % channels.length];
    this.onChannelChange({ value: next });
  }

  previousChannel(): void {
    const channels = this.channelList();
    if (!this.channel || channels.length < 2) {
      return;
    }
    const index = channels.findIndex(ch => ch.ChanId === this.channel.ChanId);
    const previous = channels[(index - 1 + channels.length) % channels.length];
    this.onChannelChange({ value: previous });
  }
}
